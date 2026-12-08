#include "goplsclient.h"

#include <QJsonDocument>
#include <utility>

GoplsClient::GoplsClient(QObject *parent) :
    QObject(parent), m_process(new QProcess(this)), m_nextId(1),
    m_stopping(false)
{
    connect(m_process,SIGNAL(readyReadStandardOutput()),this,SLOT(readOutput()));
    connect(m_process,SIGNAL(readyReadStandardError()),this,SLOT(readError()));
    connect(m_process,SIGNAL(finished(int,QProcess::ExitStatus)),this,SLOT(processFinished(int,QProcess::ExitStatus)));
    connect(m_process, &QProcess::started, this, &GoplsClient::processStarted);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        if (!m_stopping) {
            emit logMessage(QString("Failed to start gopls: %1").arg(m_process->errorString()), true);
        }
        m_stopping = true;
        processFinished(0, QProcess::CrashExit);
    });
    m_startTimeout.setSingleShot(true);
    m_startTimeout.setInterval(3000);
    connect(&m_startTimeout, &QTimer::timeout, this, [this] {
        m_stopping = true;
        emit logMessage("Timed out waiting for gopls to start", true);
        m_process->kill();
    });
    m_initializeTimeout.setSingleShot(true);
    m_initializeTimeout.setInterval(10000);
    connect(&m_initializeTimeout, &QTimer::timeout, this, [this] {
        m_stopping = true;
        m_process->kill();
        emit logMessage("Timed out waiting for gopls to initialize", true);
    });
    m_stopTimeout.setSingleShot(true);
    m_killTimeout.setSingleShot(true);
    connect(&m_stopTimeout, &QTimer::timeout, this, [this] {
        if (!isRunning()) return;
        m_killTimeout.start(500);
        m_process->terminate();
    });
    connect(&m_killTimeout, &QTimer::timeout, m_process, &QProcess::kill);
}

GoplsClient::~GoplsClient()
{
    stop();
    if (isRunning() && !m_process->waitForFinished(100)) {
        m_process->kill();
    }
}

void GoplsClient::start(const QString &program, const QString &workingDirectory,
                        const QProcessEnvironment &environment, const QJsonObject &initializeParams)
{
    if (isRunning()) {
        return;
    }
    m_buffer.clear();
    m_requests.clear();
    m_stopping = false;
    m_initializeParams = initializeParams;
    m_process->setWorkingDirectory(workingDirectory);
    m_process->setProcessEnvironment(environment);
    m_startTimeout.start();
    m_process->start(program, {"serve"});
}

void GoplsClient::processStarted()
{
    m_startTimeout.stop();
    if (m_stopping) {
        m_process->closeWriteChannel();
        return;
    }
    m_initializeTimeout.start();
    request("initialize", std::exchange(m_initializeParams, {}));
}

void GoplsClient::stop()
{
    if (!isRunning() || m_stopping) {
        return;
    }
    const bool initializing = m_startTimeout.isActive() || m_initializeTimeout.isActive();
    m_startTimeout.stop();
    m_initializeTimeout.stop();
    m_stopping = true;
    m_stopTimeout.start(500);
    if (initializing) {
        m_process->closeWriteChannel();
    } else {
        request("shutdown", QJsonValue());
    }
}

void GoplsClient::exitServer()
{
    notify("exit");
    m_process->closeWriteChannel();
}

bool GoplsClient::isRunning() const
{
    return m_process->state() != QProcess::NotRunning;
}

bool GoplsClient::isStopping() const
{
    return m_stopping && isRunning();
}

int GoplsClient::request(const QString &method, const QJsonValue &params)
{
    int id = m_nextId++;
    QJsonObject message;
    message.insert("jsonrpc","2.0");
    message.insert("id",id);
    message.insert("method",method);
    if (!params.isUndefined()) {
        message.insert("params",params);
    }
    m_requests.insert(id,method);
    writeMessage(message);
    return id;
}

void GoplsClient::notify(const QString &method, const QJsonValue &params)
{
    QJsonObject message;
    message.insert("jsonrpc","2.0");
    message.insert("method",method);
    if (!params.isUndefined()) {
        message.insert("params",params);
    }
    writeMessage(message);
}

void GoplsClient::reply(int id, const QJsonValue &result)
{
    QJsonObject message;
    message.insert("jsonrpc","2.0");
    message.insert("id",id);
    message.insert("result",result);
    writeMessage(message);
}

void GoplsClient::writeMessage(const QJsonObject &message)
{
    if (!isRunning()) {
        return;
    }
    QByteArray body = QJsonDocument(message).toJson(QJsonDocument::Compact);
    QByteArray header = "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n";
    m_process->write(header);
    m_process->write(body);
}

void GoplsClient::readOutput()
{
    m_buffer += m_process->readAllStandardOutput();
    for (;;) {
        int headerEnd = m_buffer.indexOf("\r\n\r\n");
        if (headerEnd < 0) {
            return;
        }
        QByteArray header = m_buffer.left(headerEnd);
        int contentLength = -1;
        foreach (QByteArray line, header.split('\n')) {
            line = line.trimmed();
            if (line.toLower().startsWith("content-length:")) {
                contentLength = line.mid(15).trimmed().toInt();
                break;
            }
        }
        if (contentLength < 0) {
            emit logMessage("Invalid LSP response header",true);
            m_buffer.remove(0,headerEnd+4);
            continue;
        }
        if (m_buffer.size() < headerEnd+4+contentLength) {
            return;
        }
        QByteArray body = m_buffer.mid(headerEnd+4,contentLength);
        m_buffer.remove(0,headerEnd+4+contentLength);
        QJsonParseError parseError;
        QJsonDocument document = QJsonDocument::fromJson(body,&parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            emit logMessage(QString("Invalid JSON from gopls: %1").arg(parseError.errorString()),true);
            continue;
        }
        dispatch(document.object());
    }
}

void GoplsClient::dispatch(const QJsonObject &message)
{
    if (m_stopping) {
        if (message.contains("id") && !message.contains("method")
            && m_requests.take(message.value("id").toInt()) == "shutdown") {
            exitServer();
        }
        return;
    }
    if (message.contains("method")) {
        if (message.contains("id")) {
            emit serverRequest(message.value("id").toInt(),message.value("method").toString(),message.value("params"));
        } else {
            emit notification(message.value("method").toString(),message.value("params"));
        }
        return;
    }
    int id = message.value("id").toInt();
    QString method = m_requests.take(id);
    if (method == "initialize") {
        m_initializeTimeout.stop();
        if (message.contains("error")) {
            const auto error = message.value("error").toObject();
            m_stopping = true;
            m_process->kill();
            emit logMessage(QString("gopls initialization failed: %1").arg(error.value("message").toString()),true);
            return;
        }
        notify("initialized",QJsonObject());
        emit initialized();
    }
    emit response(id,method,message.value("result"),message.value("error").toObject());
}

void GoplsClient::readError()
{
    QString message = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
    if (!message.isEmpty()) {
        emit logMessage(message,false);
    }
}

void GoplsClient::processFinished(int, QProcess::ExitStatus)
{
    m_startTimeout.stop();
    m_initializeTimeout.stop();
    m_stopTimeout.stop();
    m_killTimeout.stop();
    m_requests.clear();
    m_initializeParams = {};
    if (!m_stopping) {
        emit logMessage("gopls stopped unexpectedly",true);
    }
    emit stopped();
}
