#include "liteapi/liteapi.h"
#include "liteeditorapi/liteeditorapi.h"
#include "liteenvapi/liteenvapi.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QPlainTextEdit>
#include <QProcess>
#include <QSettings>
#include <QTextBlock>
#include <QTextLayout>
#include <QTimer>
#include <functional>

static bool waitFor(const std::function<bool()> &ready)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!ready()) {
        if (elapsed.elapsed() >= 30000) {
            return false;
        }
        QEventLoop loop;
        QTimer::singleShot(50, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return true;
}

static QByteArray fileContents(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

class SmokeTest final : public LiteApi::IPlugin
{
public:
    bool load(LiteApi::IApplication *app) override
    {
        const QString resultPath = qEnvironmentVariable("LITEIDE_SMOKE_RESULT");
        if (resultPath.isEmpty()) {
            return false;
        }
        QElapsedTimer startup;
        startup.start();
        auto *timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, [app, timer, resultPath, startup] {
            // Allow the regular startup path to open the command-line file.
            auto *editor = app->editorManager()->currentEditor();
            const bool opened = editor && QFileInfo(editor->filePath()).fileName() == QStringLiteral("main.go");
            if (!opened && startup.elapsed() < 30000) {
                return;
            }
            timer->stop();
            const bool expectGopls = qEnvironmentVariable("LITEIDE_SMOKE_GOPLS") == QStringLiteral("true");
            const QByteArray error = opened ? verify(app, editor, expectGopls) : QByteArray("Go source file did not open");
            QFile result(resultPath);
            QByteArray report = error.isEmpty() ? QByteArray("passed\n") : error + '\n';
            if (!error.isEmpty()) {
                for (auto *output : app->mainWindow()->findChildren<QPlainTextEdit *>()) {
                    if (output->isReadOnly()) {
                        report += output->toPlainText().right(4000).toUtf8() + '\n';
                    }
                }
            }
            const bool written = result.open(QIODevice::WriteOnly) && result.write(report) == report.size();
            QCoreApplication::exit(written && error.isEmpty() ? 0 : 1);
        });
        timer->start(50);
        return true;
    }

private:
    static QAction *action(LiteApi::IApplication *app, const QString &name)
    {
        const auto *info = app->actionManager()->actionInfo(name);
        return info ? info->action : nullptr;
    }

    static QByteArray verifyBuildAndRun(LiteApi::IApplication *app, const QDir &project, const QByteArray &expected)
    {
        auto *build = action(app, QStringLiteral("BuildAndRun"));
        if (!build || !build->isEnabled()) {
            return "Build and Run action unavailable";
        }
        build->trigger();
        const QString result = project.filePath(QStringLiteral("run result.txt"));
        if (!waitFor([&] { return fileContents(result) == expected; })) {
            return "Build and Run did not execute the multi-file project";
        }
        return {};
    }

    static QByteArray verify(LiteApi::IApplication *app, LiteApi::IEditor *editor, bool expectGopls)
    {
        auto *text = LiteApi::getPlainTextEdit(editor);
        if (!text || editor->mimeType() != QStringLiteral("text/x-gosrc") ||
            !waitFor([&] {
                const auto *layout = text->document()->firstBlock().layout();
                return layout && !layout->formats().isEmpty();
            })) {
            return "Go editor or syntax highlighting unavailable";
        }

        text->document()->setModified(true);
        if (!app->editorManager()->saveEditor(editor) ||
            !fileContents(editor->filePath()).contains("func main() {")) {
            return "Go formatting on save failed";
        }

        auto *definition = qobject_cast<QAction *>(app->extension()->findObject("LiteApi.GoplsDefinitionAction"));
        auto *service = app->extension()->findObject("LiteApi.IGoplsService");
        auto *server = service ? service->findChild<QProcess *>() : nullptr;
        if (!definition || !server) {
            return "Could not identify the gopls definition action and process";
        }
        if (app->settings()->value(QStringLiteral("gopls/usefeatures"), false).toBool() != expectGopls) {
            return "The package profile did not preserve the expected language service preference";
        }
        const QDir project = QFileInfo(editor->filePath()).absoluteDir();
        if (!expectGopls) {
            bool started = server->state() != QProcess::NotRunning;
            QObject monitor;
            connect(server, &QProcess::stateChanged, &monitor, [&](QProcess::ProcessState state) {
                started |= state != QProcess::NotRunning;
            });
            const QByteArray error = verifyBuildAndRun(app, project, "core old dependency");
            if (started || definition->isEnabled()) {
                return "gopls started with the language service disabled";
            }
            return error;
        }
        if (!waitFor([&] { return definition->isEnabled(); })) {
            return "gopls did not initialize";
        }
        const qint64 pid = server->processId();
        if (!pid) {
            return "Could not identify the gopls process";
        }
        auto *complete = action(app, QStringLiteral("CodeComplete"));
        auto *completer = LiteApi::findExtensionObject<LiteApi::ICompleter *>(editor, "LiteApi.ICompleter");
        auto cursor = text->document()->find(QStringLiteral("CrossModuleMarker"));
        if (!complete || !completer || !completer->externalMode() || cursor.isNull()) {
            return "Go completion action or target unavailable";
        }
        auto *env = static_cast<LiteApi::IEnvManager *>(app->extension()->findObject("LiteApi.IEnvManager"));
        if (!env) {
            return "Go environment manager unavailable";
        }
        {
            QEventLoop refreshed;
            QTimer deadline;
            deadline.setSingleShot(true);
            connect(&deadline, &QTimer::timeout, &refreshed, &QEventLoop::quit);
            if (!connect(env, SIGNAL(currentEnvChanged(LiteApi::IEnv*)), &refreshed, SLOT(quit()))) {
                return "Go environment refresh signal unavailable";
            }
            deadline.start(15000);
            env->reloadCurrentEnv();
            refreshed.exec();
            if (!deadline.isActive()) {
                return "Go environment refresh did not finish";
            }
        }
        if (!completer->externalMode()) {
            return "Refreshing the Go environment took completion control away from the active gopls";
        }
        const int symbolStart = cursor.selectionStart();
        cursor.setPosition(symbolStart + 5);
        text->setTextCursor(cursor);
        complete->trigger();
        if (!waitFor([&] {
            const auto *popup = completer->popup();
            const auto *model = popup && popup->isVisible() ? popup->model() : nullptr;
            for (int row = 0; model && row < model->rowCount(); ++row) {
                if (model->index(row, 0).data().toString().contains(QStringLiteral("CrossModuleMarker"))) {
                    return true;
                }
            }
            return false;
        })) {
            return "gopls completion omitted the cross-module symbol";
        }
        completer->hidePopup();

        const QString modulePath = project.filePath(QStringLiteral("go.mod"));
        auto *module = app->fileManager()->openEditor(modulePath);
        auto *moduleText = module ? LiteApi::getPlainTextEdit(module) : nullptr;
        auto replacement = moduleText ? moduleText->document()->find(QStringLiteral("../library")) : QTextCursor();
        if (replacement.isNull()) {
            return "Could not edit the Go module replacement";
        }
        replacement.insertText(QStringLiteral("../replacement"));
        auto *editors = app->editorManager();
        if (!editors->saveEditor(module) || !fileContents(modulePath).contains("../replacement")) {
            return "Could not save the Go module replacement";
        }

        editors->setCurrentEditor(editor);
        cursor.setPosition(symbolStart + 1);
        text->setTextCursor(cursor);
        definition->trigger();
        const QString expected = QFileInfo(project.filePath(QStringLiteral("../replacement/library.go"))).canonicalFilePath();
        if (expected.isEmpty() || !waitFor([&] {
            const auto *current = app->editorManager()->currentEditor();
            return current && QFileInfo(current->filePath()).canonicalFilePath() == expected;
        })) {
            return "gopls definition did not open the replacement dependency after saving go.mod";
        }
        if (server->processId() != pid) {
            return "Following a definition into a local Go replacement restarted gopls";
        }
        auto *dependency = app->editorManager()->currentEditor();

        app->editorManager()->setCurrentEditor(editor);
        const QByteArray error = verifyBuildAndRun(app, project, "core Go workflow");
        if (!error.isEmpty()) {
            return error;
        }

        if (!app->fileManager()->openEditor(project.filePath(QStringLiteral("notes.txt"))) ||
            !editors->closeEditor(dependency)) {
            return "Could not switch to text with a Go editor still open";
        }
        QEventLoop closeEvents;
        QTimer::singleShot(0, &closeEvents, &QEventLoop::quit);
        closeEvents.exec();
        if (server->processId() != pid) {
            return "gopls stopped while a Go editor was still open";
        }
        const QString mainPath = editor->filePath();
        if (!editors->closeEditor(editor) || !waitFor([&] {
            return server->state() == QProcess::NotRunning && !definition->isEnabled();
        })) {
            return "gopls stayed active after closing all Go editors";
        }
        if (!app->fileManager()->openEditor(mainPath) || !waitFor([&] {
            return server->state() == QProcess::Running && definition->isEnabled();
        })) {
            return "gopls did not restart when reopening the Go file";
        }
        return {};
    }
};

class SmokeTestFactory final : public LiteApi::PluginFactoryT<SmokeTest>
{
    Q_OBJECT
    Q_INTERFACES(LiteApi::IPluginFactory)
    Q_PLUGIN_METADATA(IID "liteidex.SmokeTest")

public:
    SmokeTestFactory()
    {
        m_info->setId(QStringLiteral("plugin/liteide_smoke"));
    }
};

#include "smoke-ide.moc"
