#include "codexclient.h"

#include <QJsonDocument>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <utility>

CodexClient::CodexClient(QObject *parent) : QObject(parent)
{
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this] { fail(tr("Codex did not complete initialization.")); });
}

CodexClient::~CodexClient()
{
    stop();
    if (m_stopping) {
        m_stopping->disconnect(this);
        m_stopping->kill();
        m_stopping->waitForFinished(500);
    }
}

void CodexClient::launch(QProcess *process, const QString &program, QStringList arguments)
{
#ifdef Q_OS_WIN
    if (QFileInfo(program).suffix().compare("cmd", Qt::CaseInsensitive) == 0) {
        // npm installs a cmd shim. Run its JS entry directly so TOML arguments
        // and project paths never pass through cmd.exe quoting.
        const QDir bin = QFileInfo(program).absoluteDir();
        const QString script = bin.filePath("node_modules/@openai/codex/bin/codex.js");
        if (QFileInfo::exists(script)) {
            QString node = bin.filePath("node.exe");
            if (!QFileInfo::exists(node))
                node = QStandardPaths::findExecutable("node.exe");
            arguments.prepend(script);
            process->start(node, arguments);
            return;
        }
    }
#endif
    process->start(program, arguments);
}

void CodexClient::start(const QString &program, const QStringList &arguments, const QProcessEnvironment &environment, const QString &workspace)
{
    stop();
    m_pendingLaunch = Launch{program, arguments, environment, workspace};
    launchPending();
}

void CodexClient::launchPending()
{
    if (m_stopping || !m_pendingLaunch) return;
    const auto launchInfo = std::move(*m_pendingLaunch);
    m_pendingLaunch.reset();

    auto *process = new QProcess(this);
    m_process = process;
    process->setProcessEnvironment(launchInfo.environment);
    process->setWorkingDirectory(launchInfo.workspace.isEmpty() ? QDir::homePath() : launchInfo.workspace);
    connect(process, &QProcess::readyReadStandardError, this, [this, process] {
        const auto chunk = process->readAllStandardError();
        if (m_timeout.isActive())
            m_startupError = m_startupError.append(chunk).right(2048);
    });
    connect(process, &QProcess::started, this, [this] {
        request("initialize", {{"clientInfo", QJsonObject{{"name", "liteide"}, {"title", "LiteIDE"}, {"version", "1"}}}},
                [this](const QJsonObject &result, const QString &error) {
            if (!error.isEmpty()) {
                fail(error);
                return;
            }
            m_timeout.stop();
            m_startupError.clear();
            send({{"method", "initialized"}});
            emit ready(result.value("userAgent").toString());
        });
    });
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process] { readMessages(process); });
    connect(process, &QProcess::errorOccurred, this, [this, process] { fail(process->errorString()); });
    connect(process, &QProcess::finished, this, [this](int code) { fail(tr("Codex exited (%1).").arg(code)); });
    m_timeout.start(15000);
    launch(process, launchInfo.program, launchInfo.arguments);
}

void CodexClient::stop()
{
    m_timeout.stop();
    m_pendingLaunch.reset();
    m_buffer.clear();
    m_startupError.clear();
    m_pending.clear();

    auto *process = std::exchange(m_process, nullptr);
    if (!process) return;
    process->disconnect(this);
    if (process->state() == QProcess::NotRunning) {
        process->deleteLater();
        return;
    }

    m_stopping = process;
    connect(process, &QProcess::finished, this, [this, process] { finishStopping(process); });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) finishStopping(process);
    });
    process->closeWriteChannel();
    QTimer::singleShot(200, process, [process] {
        if (process->state() == QProcess::NotRunning) return;
        QTimer::singleShot(300, process, [process] { process->kill(); });
        process->terminate();
    });
}

void CodexClient::finishStopping(QProcess *process)
{
    if (process != m_stopping) return;
    m_stopping = nullptr;
    process->deleteLater();
    launchPending();
}

void CodexClient::fail(const QString &reason)
{
    QString diagnostic = QString::fromUtf8(m_startupError).trimmed();
    if (m_process && !diagnostic.isEmpty()) {
        const auto env = m_process->processEnvironment();
        for (const auto &name : {"DEEPSEEK_API_KEY", "OPENAI_API_KEY", "CODEX_API_KEY"}) {
            const auto secret = env.value(name);
            if (!secret.isEmpty())
                diagnostic.replace(secret, QStringLiteral("***"));
        }
    }
    stop();
    emit failed(diagnostic.isEmpty() ? reason : reason + '\n' + diagnostic);
}

void CodexClient::send(const QJsonObject &message)
{
    if (m_process)
        m_process->write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
}

void CodexClient::request(const QString &method, const QJsonObject &params, Reply reply)
{
    auto *process = m_process;
    if (!process) return;
    const int id = ++m_sequence;
    m_pending.insert(id, std::move(reply));
    send({{"id", id}, {"method", method}, {"params", params}});
    QTimer::singleShot(30000, process, [this, process, id, method] {
        if (process == m_process && m_pending.contains(id))
            fail(tr("Codex timed out during %1.").arg(method));
    });
}

void CodexClient::answer(const QJsonValue &id, const QJsonObject &result)
{
    send({{"id", id}, {"result", result}});
}

void CodexClient::readMessages(QProcess *source)
{
    if (source != m_process) return;
    m_buffer += source->readAllStandardOutput();
    qsizetype begin = 0;
    while (source == m_process) {
        const auto end = m_buffer.indexOf('\n', begin);
        if (end < 0) {
            m_buffer.remove(0, begin);
            return;
        }
        const auto message = QJsonDocument::fromJson(m_buffer.mid(begin, end - begin)).object();
        begin = end + 1;
        if (message.isEmpty()) {
            fail(tr("Invalid response from Codex."));
            return;
        }
        const auto method = message.value("method").toString();
        const auto id = message.value("id");
        const auto params = message.value("params").toObject();
        if (method.isEmpty()) {
            auto reply = m_pending.take(id.toInt());
            if (reply)
                reply(message.value("result").toObject(), message.value("error").toObject().value("message").toString());
        } else if (id.isUndefined()) {
            emit notification(method, params);
        } else if (method == "item/commandExecution/requestApproval" || method == "item/fileChange/requestApproval"
                   || method == "item/permissions/requestApproval") {
            emit serverRequest(id, method, params);
        } else {
            send({{"id", id}, {"error", QJsonObject{{"code", -32601}, {"message", "Unsupported client request"}}}});
        }
    }
}
