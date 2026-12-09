#include "gotoolinstaller.h"
#include "liteenvapi.h"
#include "liteapi/liteutil.h"

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStringConverter>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <utility>

namespace LiteApi {

QString goToolPath(IApplication *app, const QString &name)
{
    return app->settings()->value(QStringLiteral("go/toolPath/") + name).toString();
}

void setGoToolPath(IApplication *app, const QString &name, const QString &path)
{
    updateSetting(app->settings(), QStringLiteral("go/toolPath/") + name, path, QString());
}

QString findGoTool(const QString &name, const QProcessEnvironment &environment, const QString &path)
{
    if (!path.isEmpty()) {
        const QFileInfo file(path);
        return file.isAbsolute() && file.isFile() && file.isExecutable() ? file.absoluteFilePath() : QString();
    }
    auto paths = environment.value("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
    const auto gobin = environment.value("GOBIN");
    if (!gobin.isEmpty()) {
        paths.prepend(gobin);
    }
    paths.removeDuplicates();
    return QStandardPaths::findExecutable(name, paths);
}

class GoToolInstaller final : public QDialog
{
    Q_OBJECT
    enum class Step { Probe, ResolveModule, Install };

public:
    GoToolInstaller(QWidget *parent, const QString &name, const QString &package, const QString &module,
                    const QProcessEnvironment &environment, std::function<void()> installed)
        : QDialog(parent), m_name(name), m_package(package), m_module(module), m_installed(std::move(installed))
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle(tr("Install %1").arg(name));
        setWindowModality(Qt::WindowModal);
        resize(620, 320);
        auto *layout = new QVBoxLayout(this);
        m_status = new QLabel(tr("Checking the Go toolchain…"), this);
        m_status->setTextFormat(Qt::PlainText);
        m_status->setWordWrap(true);
        layout->addWidget(m_status);
        m_output = new QPlainTextEdit(this);
        m_output->setReadOnly(true);
        m_output->setMaximumBlockCount(2000);
        layout->addWidget(m_output);
        m_buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
        connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(m_buttons);

        const auto paths = environment.value("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
        const auto go = QStandardPaths::findExecutable(QStringLiteral("go"), paths);
        if (go.isEmpty()) {
            finish(tr("Go was not found. Install the Go SDK or configure its path in Settings."));
            return;
        }
        if (!m_directory.isValid()) {
            finish(tr("Could not create a temporary directory for the installation."));
            return;
        }
        m_process.setProgram(go);
        m_process.setWorkingDirectory(m_directory.path());
        m_process.setProcessEnvironment(environment);
        connect(&m_process, &QProcess::readyReadStandardOutput, this, [this] {
            if (m_step != Step::Probe) {
                appendOutput(m_process.readAllStandardOutput());
            }
        });
        connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
            appendOutput(m_process.readAllStandardError());
        });
        connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                finish(m_process.errorString());
            }
        });
        connect(&m_process, &QProcess::finished, this, &GoToolInstaller::processFinished);
        m_process.start(go, {"env", "-json", "GOHOSTOS", "GOHOSTARCH", "GOBIN", "GOPATH"});
    }

    void reject() override
    {
        if (m_process.state() != QProcess::NotRunning) {
            m_process.disconnect(this);
            m_process.kill();
        }
        QDialog::reject();
    }

private:
    void appendOutput(const QByteArray &output)
    {
        m_output->moveCursor(QTextCursor::End);
        m_output->insertPlainText(m_decoder(output));
    }

    void runCommand(Step step, const QStringList &args)
    {
        m_step = step;
        m_output->appendPlainText(QStringLiteral("go ") + args.join(' ') + '\n');
        m_process.setArguments(args);
        m_process.start();
    }

    void processFinished(int exitCode, QProcess::ExitStatus status)
    {
        const auto output = m_process.readAllStandardOutput();
        if (status != QProcess::NormalExit || exitCode != 0) {
            appendOutput(output);
            const QString log = m_output->toPlainText();
            if (log.contains("502 Bad Gateway") || log.contains("503 Service Unavailable")
                || log.contains("504 Gateway Timeout")) {
                finish(tr("Could not install %1. Check GOPROXY in Settings → Environment Variables → Go, then try again.").arg(m_name));
            } else {
                finish(tr("Could not install %1.").arg(m_name));
            }
            return;
        }
        if (m_step == Step::Probe) {
            const auto host = QJsonDocument::fromJson(output).object();
            const auto os = host.value("GOHOSTOS").toString();
            const auto arch = host.value("GOHOSTARCH").toString();
            if (os.isEmpty() || arch.isEmpty()) {
                finish(tr("Could not determine the native Go target."));
                return;
            }
            const auto gopaths = normalizedGoPaths(host.value("GOPATH").toString().split(QDir::listSeparator()));
            const auto gobin = host.value("GOBIN").toString();
            if (gobin.isEmpty() && gopaths.isEmpty()) {
                finish(tr("Go did not report an installation directory."));
                return;
            }
            const auto bin = gobin.isEmpty() ? QDir(gopaths.first()).filePath("bin") : gobin;
            m_executable = QDir(bin).filePath(m_name + (os == "windows" ? QStringLiteral(".exe") : QString()));

            auto environment = m_process.processEnvironment();
            environment.insert("GOOS", os);
            environment.insert("GOARCH", arch);
            environment.insert("GOWORK", QStringLiteral("off"));
            m_process.setProcessEnvironment(environment);
            m_process.setProcessChannelMode(QProcess::MergedChannels);
            if (m_module.isEmpty()) {
                m_status->setText(tr("Building and installing %1…").arg(m_name));
                runCommand(Step::Install, {"install", "-v", m_package});
                return;
            }
            // Resolve the known module first so Go does not query the executable package as a module.
            QFile mod(m_directory.filePath(QStringLiteral("go.mod")));
            const QByteArray contents("module liteide-tool-install\n\ngo 1.18\n");
            if (!mod.open(QIODevice::WriteOnly) || mod.write(contents) != contents.size() || !mod.flush()) {
                finish(tr("Could not create the temporary Go module."));
                return;
            }
            mod.close();
            m_status->setText(tr("Resolving the module for %1…").arg(m_name));
            runCommand(Step::ResolveModule, {"get", m_module});
            return;
        }
        appendOutput(output);
        if (m_step == Step::ResolveModule) {
            m_status->setText(tr("Building and installing %1…").arg(m_name));
            runCommand(Step::Install, {"install", "-mod=mod", "-v", m_package});
            return;
        }
        const QFileInfo executable(m_executable);
        if (!executable.isFile() || !executable.isExecutable()) {
            finish(tr("The Go command completed, but %1 was not found at %2.").arg(m_name, m_executable));
            return;
        }
        finish(tr("%1 is installed.").arg(m_name));
        if (m_installed) {
            m_installed();
        }
    }

    void finish(const QString &message)
    {
        m_status->setText(message);
        m_buttons->setStandardButtons(QDialogButtonBox::Close);
    }

    QString m_name;
    QString m_package;
    QString m_module;
    QString m_executable;
    std::function<void()> m_installed;
    QTemporaryDir m_directory;
    QProcess m_process;
    QStringDecoder m_decoder{QStringDecoder::Utf8};
    QLabel *m_status;
    QPlainTextEdit *m_output;
    QDialogButtonBox *m_buttons;
    Step m_step = Step::Probe;
};

void installGoTool(IApplication *app, const QString &name, const QString &package, std::function<void()> installed,
                   const QString &module)
{
    const QString objectName = QStringLiteral("goToolInstaller/") + name;
    if (auto *existing = app->mainWindow()->findChild<GoToolInstaller *>(objectName)) {
        existing->raise();
        existing->activateWindow();
        return;
    }
    auto *parent = QApplication::activeModalWidget();
    auto *dialog = new GoToolInstaller(parent ? parent : app->mainWindow(), name, package, module,
                                       getGoEnvironment(app), std::move(installed));
    dialog->setObjectName(objectName);
    dialog->show();
}

} // namespace LiteApi

#include "gotoolinstaller.moc"
