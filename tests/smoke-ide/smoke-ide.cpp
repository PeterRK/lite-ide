#include "liteapi/liteapi.h"
#include "liteapi/liteids.h"
#include "liteeditorapi/liteeditorapi.h"
#include "liteenvapi/liteenvapi.h"
#include "quickopenapi/quickopenapi.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHelpEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPluginLoader>
#include <QPushButton>
#include <QSettings>
#include <QTabBar>
#include <QTextBlock>
#include <QTextLayout>
#include <QTimer>
#include <QToolBar>
#include <QToolTip>
#include <functional>
#include <memory>

QByteArray verifyAssistant(LiteApi::IApplication *app);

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

// A headless window system can dismiss a tooltip before the next waitFor poll.
class ShownToolTips final : public QObject
{
public:
    ShownToolTips() { qApp->installEventFilter(this); }
    QStringList texts;

private:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::Show) {
            auto *label = qobject_cast<QLabel *>(object);
            if (label && label->windowType() == Qt::ToolTip) {
                texts.append(label->text());
            }
        }
        return false;
    }
};

class SmokeTest final : public LiteApi::IPlugin
{
public:
    bool load(LiteApi::IApplication *app) override
    {
        const QString resultPath = qEnvironmentVariable("LITEIDE_SMOKE_RESULT");
        if (resultPath.isEmpty()) {
            return false;
        }
        QPluginLoader loader(qEnvironmentVariable("LITEIDE_SMOKE_WELCOME"));
        auto *factory = qobject_cast<LiteApi::IPluginFactory *>(loader.instance());
        auto *welcome = factory ? factory->createPlugin() : nullptr;
        if (!welcome) {
            return false;
        }
        welcome->setParent(this);
        if (!welcome->load(app)) {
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
            QByteArray error;
            if (!opened)
                error = "Go source file did not open";
            else if (qEnvironmentVariableIsSet("LITEIDE_ASSISTANT_FIXTURE"))
                error = verifyAssistant(app);
            else
                error = verify(app, editor, expectGopls);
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
    static QAction *action(LiteApi::IApplication *app, const QString &name, LiteApi::IEditor *editor = nullptr)
    {
        auto *actions = app->actionManager();
        const auto *info = editor ? actions->getActionContext(editor, QStringLiteral("Editor"))->actionInfo(name)
                                  : actions->actionInfo(name);
        return info ? info->action : nullptr;
    }

    static bool completionVisible(LiteApi::ICompleter *completer, const QString &symbol)
    {
        const auto *popup = completer->popup();
        const auto *model = popup && popup->isVisible() ? popup->model() : nullptr;
        for (int row = 0; model && row < model->rowCount(); ++row) {
            if (model->index(row, 0).data().toString().contains(symbol)) {
                return true;
            }
        }
        return false;
    }

    static bool buildFinished(LiteApi::IApplication *app)
    {
        auto *build = app->extension()->findObject(QStringLiteral("LiteApi.ILiteBuild"));
        auto *process = build ? build->findChild<QProcess *>(Qt::FindDirectChildrenOnly) : nullptr;
        return process && process->state() == QProcess::NotRunning;
    }

    static QByteArray verifyBuildAndRun(LiteApi::IApplication *app, const QDir &project, const QByteArray &expected)
    {
        auto *build = action(app, QStringLiteral("BuildAndRun"));
        if (!build || !build->isEnabled()) {
            return "Build and Run action unavailable";
        }
        const QString result = project.filePath(QStringLiteral("run result \U0001F680.txt"));
        if (QFileInfo::exists(result) && !QFile::remove(result)) {
            return "Could not reset the Build and Run test result";
        }
        build->trigger();
        if (!waitFor([&] { return fileContents(result) == expected && buildFinished(app); })) {
            return "Build and Run did not execute the multi-file project";
        }
        return {};
    }

    static QByteArray verifyTaggedCommand(LiteApi::IApplication *app, const QDir &project)
    {
        const QString modulePath = project.filePath(QStringLiteral("../Tagged command/go.mod"));
        auto *module = app->fileManager()->openEditor(modulePath);
        if (!module) {
            return "Could not open the module for the tagged command";
        }
        const QDir root = QFileInfo(module->filePath()).absoluteDir();
        const QString settingsKey = QStringLiteral("litebuild-custom/") + root.absolutePath();
        app->settings()->setValue(settingsKey + QStringLiteral("#BuildFlags"), QStringLiteral("-tags liteide_smoke"));
        const QByteArray discoveryError = verifyBuildAndRun(app, root, "tagged command");
        if (!discoveryError.isEmpty()) {
            return discoveryError;
        }
        app->settings()->setValue(settingsKey + QStringLiteral("#BuildArgs"), QStringLiteral("./cmd/app"));
        return verifyBuildAndRun(app, root, "tagged command");
    }

    static QByteArray verifyAsyncSaveAll(LiteApi::IApplication *app, LiteApi::IEditor *editor, const QDir &project)
    {
        const QString valuePath = project.filePath(QStringLiteral("value.go"));
        auto *secondary = app->fileManager()->openEditor(valuePath);
        auto *mainText = LiteApi::getPlainTextEdit(editor);
        auto *valueText = LiteApi::getPlainTextEdit(secondary);
        auto *saveAll = action(app, QStringLiteral("SaveAllFiles"));
        if (!mainText || !valueText || !saveAll || !saveAll->isEnabled()) {
            return "Could not open both Go documents for asynchronous Save All";
        }
        mainText->setPlainText(mainText->toPlainText().replace(QStringLiteral("func main() {"),
                                                             QStringLiteral("func main(){")));
        valueText->setPlainText(QStringLiteral("package main\nfunc value()string{return \"core \"}\n"));
        mainText->document()->setModified(true);
        valueText->document()->setModified(true);
        app->settings()->setValue(QStringLiteral("golangfmt/syncfmt"), false);
        app->optionManager()->emitApplyOption(QStringLiteral("option/golangfmt"));
        saveAll->trigger();
        if (!waitFor([&] {
            return fileContents(editor->filePath()).contains("func main() {") &&
                   fileContents(valuePath).contains("func value() string { return \"core \" }");
        })) {
            return "Asynchronous Save All dropped a Go formatting request";
        }
        app->editorManager()->setCurrentEditor(editor);
        return {};
    }

    static QByteArray verifyBuildErrorNavigation(LiteApi::IApplication *app, const QDir &project)
    {
        const auto fileName = QStringLiteral("\u5931\u8d25 \u6587\u4ef6.go");
        const auto path = project.filePath(fileName);
        {
            QFile file(path);
            const QByteArray source("package main\n\nfunc broken() {\n\t_ = missingName\n}\n");
            if (!file.open(QIODevice::WriteOnly) || file.write(source) != source.size()) {
                return "Could not create the Go compiler error fixture";
            }
        }
        action(app, QStringLiteral("BuildAndRun"))->trigger();
        QPlainTextEdit *output = nullptr;
        QTextCursor diagnostic;
        if (!waitFor([&] {
            for (auto *widget : app->mainWindow()->findChildren<QPlainTextEdit *>()) {
                if (!widget->isReadOnly()) {
                    continue;
                }
                diagnostic = widget->document()->find(fileName + QStringLiteral(":4:"));
                if (!diagnostic.isNull() && buildFinished(app)) {
                    output = widget;
                    return true;
                }
            }
            return false;
        })) {
            return "Go Build and Run did not show the expected compiler error";
        }
        if (!QMetaObject::invokeMethod(output, "dbclickEvent", Q_ARG(QTextCursor, diagnostic))) {
            return "Could not open the compiler diagnostic from build output";
        }
        auto *current = app->editorManager()->currentEditor();
        const auto *text = current ? LiteApi::getPlainTextEdit(current) : nullptr;
        if (!text || QFileInfo(current->filePath()) != QFileInfo(path) || text->textCursor().blockNumber() != 3) {
            return "Build output did not navigate to the Go error in the Unicode filename";
        }
        return {};
    }

    static void sendMouse(QWidget *viewport, const QPoint &pos, QEvent::Type type,
                          Qt::KeyboardModifiers modifiers = Qt::ControlModifier)
    {
        const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const auto buttons = type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton;
        QMouseEvent event(type, QPointF(pos), QPointF(viewport->mapToGlobal(pos)),
                          button, buttons, modifiers);
        QApplication::sendEvent(viewport, &event);
    }

    static QByteArray verifyGoplsRecovery(LiteApi::IApplication *app, const QString &mainPath,
                                          QAction *definition, const QString &symbol)
    {
        const auto type = QStringLiteral("option/gopls");
        std::unique_ptr<LiteApi::IOption> option;
        for (auto *factory : app->optionManager()->factoryList()) {
            if (factory->mimeTypes().contains(type)) {
                option.reset(factory->create(type));
                break;
            }
        }
        auto *widget = option ? option->widget() : nullptr;
        auto *retry = widget ? widget->findChild<QPushButton *>(QStringLiteral("retryButton")) : nullptr;
        auto *hint = widget ? widget->findChild<QLabel *>(QStringLiteral("recoveryLabel")) : nullptr;
        if (!retry || !hint) {
            return "Code Assistance has no gopls recovery controls";
        }
        option->load();
        if (!retry->isHidden() || !hint->isHidden()) {
            return "Code Assistance showed recovery before gopls failed";
        }

#ifdef Q_OS_WIN
        const auto toolName = QStringLiteral("gopls.exe");
#else
        const auto toolName = QStringLiteral("gopls");
#endif
        // The runner enables this test only in a temporary extraction.
        const QString program = QDir(app->applicationPath()).filePath(toolName);
        const QString saved = program + QStringLiteral(".smoke-backup");
        if (!QFile::rename(program, saved)) {
            return "Could not stage the bundled gopls for the recovery test";
        }
        QByteArray failure;
        {
            QFile broken(program);
            const QByteArray invalidBinary("invalid gopls test binary");
            if (!broken.open(QIODevice::WriteOnly) || broken.write(invalidBinary) != invalidBinary.size()) {
                failure = "Could not create the invalid gopls test binary";
            }
        }
        if (failure.isEmpty() && !QFile::setPermissions(program, QFile::permissions(saved))) {
            failure = "Could not set the invalid gopls test binary permissions";
        }

        LiteApi::IEditor *editor = nullptr;
        QPlainTextEdit *text = nullptr;
        const QDir project = QFileInfo(mainPath).absoluteDir();
        if (failure.isEmpty()) {
            editor = app->fileManager()->openEditor(mainPath);
            text = editor ? LiteApi::getPlainTextEdit(editor) : nullptr;
            if (!text || !waitFor([&] { return !retry->isHidden() && !hint->isHidden() && !definition->isEnabled(); })) {
                failure = "Code Assistance did not offer recovery after gopls failed to start";
            } else {
                auto cursor = text->document()->find(QStringLiteral("func main() {"));
                if (!cursor.isNull()) {
                    cursor.insertText(QStringLiteral("func main( ){"));
                }
                if (cursor.isNull() || !app->editorManager()->saveEditor(editor) ||
                    !fileContents(mainPath).contains("func main() {")) {
                    failure = "Go formatting on save failed while gopls was unavailable";
                } else {
                    failure = verifyBuildAndRun(app, project, "core Go workflow");
                }
            }
        }

        if ((QFileInfo::exists(program) && !QFile::remove(program)) || !QFile::rename(saved, program)) {
            return "Could not restore the bundled gopls after the recovery test";
        }
        if (!failure.isEmpty()) {
            return failure;
        }
        retry->click();
        if (!waitFor([&] { return definition->isEnabled() && retry->isHidden() && hint->isHidden(); })) {
            return "Retry gopls did not restore the language service";
        }
        auto *complete = action(app, QStringLiteral("CodeComplete"), editor);
        auto *completer = LiteApi::findExtensionObject<LiteApi::ICompleter *>(editor, "LiteApi.ICompleter");
        auto cursor = text->document()->find(symbol);
        if (!complete || !completer || !completer->externalMode() || cursor.isNull()) {
            return "Go completion is unavailable after Retry gopls";
        }
        cursor.setPosition(cursor.selectionStart() + 3);
        text->setTextCursor(cursor);
        text->setFocus();
        complete->trigger();
        if (completer->completionPrefix() != QStringLiteral("library.") + symbol.left(3)) {
            return "Go completion did not recognize the qualified prefix after Retry gopls";
        }
        if (!waitFor([&] { return completionVisible(completer, symbol); })) {
            return "gopls omitted the cross-module completion after Retry gopls";
        }
        completer->hidePopup();
        definition->trigger();
        const QString dependency = QFileInfo(project.filePath(QStringLiteral("../replacement/library.go"))).canonicalFilePath();
        if (dependency.isEmpty() || !waitFor([&] {
            const auto *current = app->editorManager()->currentEditor();
            return current && QFileInfo(current->filePath()).canonicalFilePath() == dependency;
        })) {
            return "Cross-module definition navigation failed after Retry gopls";
        }
        return {};
    }

    static QByteArray verify(LiteApi::IApplication *app, LiteApi::IEditor *editor, bool expectGopls)
    {
        auto *quick = LiteApi::getQuickOpenManager(app);
        auto *palette = quick ? quick->findById("quickopen/command") : nullptr;
        auto *documents = quick ? quick->findById("quickopen/editor") : nullptr;
        if (!palette || !documents) return "Command palette or document switcher missing";
        documents->updateModel();
        if (!documents->filterChanged(QFileInfo(editor->filePath()).fileName()).isValid())
            return "Document switcher could not find the current file by name";
        palette->updateModel();
        QStringList commands;
        auto *model = palette->model();
        for (int row = 0; row < model->rowCount(); ++row)
            commands.append(model->index(row, 0).data().toString().section('.', -1));
        for (const auto *id : {"QuickOpen", "QuickOpenEditor", "QuickOpenSymbol", "UpperCase",
                               "GoImports", "TestBench", "ToolWindow_BuildOutput"}) {
            if (commands.count(QLatin1String(id)) != 1)
                return QByteArray("Missing or duplicated palette command: ") + id;
        }
        // An output must be reachable from the strip while collapsed and must
        // restore its own content when reopening the saved workspace.
        auto *window = app->mainWindow();
        auto *tabs = window->findChild<QToolBar *>("outputSelector");
        auto *output = window->findChild<QDockWidget *>("side_dock_8");
        auto *folders = window->findChild<QDockWidget *>("side_dock_x_Folders");
        auto *build = action(app, "ToolWindow_BuildOutput");
        auto *results = action(app, "ToolWindow_SearchResult");
        if (!tabs || !output || !folders || !build || !results ||
            window->dockWidgetArea(folders) != Qt::LeftDockWidgetArea ||
            !tabs->actions().contains(build) || !tabs->actions().contains(results))
            return "Workspace panels or output selectors missing";
        auto *folderTab = window->findChild<QTabBar *>("leftPanelTabs");
        auto *folderAction = action(app, "ToolWindow_Folders");
        auto *menus = app->actionManager();
        auto *view = menus->loadMenu(ID_MENU_VIEW);
        auto *outputs = menus->loadMenu(ID_MENU_OUTPUT);
        if (!view || !outputs || !view->actions().contains(outputs->menuAction()) ||
            !outputs->actions().contains(build) || !outputs->actions().contains(results) ||
            !view->actions().contains(folderAction) || menus->actionInfo("HideSideBar"))
            return "View menu does not expose the individual panels and output group";
        if (!folderAction || !folderTab) return "Collapsed folder tab missing";
        folderAction->setChecked(true);
        auto *header = qobject_cast<QToolBar *>(folders->titleBarWidget());
        if (!header || header->actions().isEmpty()) return "Folder header missing";
        header->actions().last()->trigger();
        if (!folderTab->isVisible() || folders->isVisible() || folderAction->isChecked())
            return "Closing folders did not expose its edge tab";
        results->setChecked(true);
        app->saveState();
        build->setChecked(true);
        if (results->isChecked() || !output->isVisible()) return "Output switch failed";
        build->setChecked(false);
        if (output->isVisible() || !tabs->isVisible()) return "Collapsed output selector unavailable";
        app->loadState();
        if (!results->isChecked() || build->isChecked() || !output->isVisible() || !folderTab->isVisible())
            return "Active output was not restored";
        const auto tabCenter = folderTab->tabRect(0).center();
        sendMouse(folderTab, tabCenter, QEvent::MouseButtonPress, Qt::NoModifier);
        sendMouse(folderTab, tabCenter, QEvent::MouseButtonRelease, Qt::NoModifier);
        if (!folders->isVisible() || folderTab->isVisible() || !results->isChecked())
            return "Clicking the collapsed folder tab did not restore the panel independently";

        // Move the inactive terminal via the output tab's real context menu.
        auto *terminal = action(app, "ToolWindow_Terminal");
        auto *rightTabs = window->findChild<QTabBar *>("rightPanelTabs");
        auto *rightDock = window->findChild<QDockWidget *>("side_dock_x_AiAssistant");
        if (!terminal || !rightTabs || !rightDock) return "Terminal layout controls missing";
        bool moved = false;
        QTimer::singleShot(0, [&] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (!menu) return;
            for (auto *entry : menu->actions()) {
                if (entry->data().toInt() == Qt::RightDockWidgetArea) {
                    entry->trigger();
                    moved = true;
                    break;
                }
            }
            menu->close();
        });
        tabs->customContextMenuRequested(tabs->actionGeometry(terminal).center());
        if (!moved || tabs->actions().contains(terminal) || terminal->isChecked() || !results->isChecked())
            return "Moving an inactive terminal changed the visible output";
        terminal->setChecked(true);
        if (!rightDock->isVisible() || !output->isVisible()) return "Terminal and search cannot open side by side";
        app->saveState();
        app->toolWindowManager()->moveToolWindow(Qt::RightDockWidgetArea, Qt::LeftDockWidgetArea, terminal, false);
        app->loadState();
        if (!terminal->isChecked() || !rightDock->isVisible() || !folderAction->isChecked() || !results->isChecked())
            return "Restoring the workspace did not restore terminal placement";
        auto *reset = window->findChild<QAction *>("restoreDefaultPanelLayout");
        if (!reset) return "Default layout action missing";
        reset->trigger();
        if (!tabs->actions().contains(terminal) || !folders->isVisible() || rightDock->isVisible() || output->isVisible())
            return "Default panel layout was not restored";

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

        if (!LiteApi::getEnvManager(app) || LiteApi::getGoEnvironment(app).contains("LITEIDE_SMOKE_OLD_ENV")) {
            return "The built-in environment service is unavailable or imported retired settings";
        }
        auto *definition = action(app, QStringLiteral("JumpToDeclaration"));
        auto *service = app->extension()->findObject("LiteApi.IGoplsService");
        auto *server = service ? service->findChild<QProcess *>() : nullptr;
        if (!definition || !server) {
            return "Could not identify the gopls definition action and process";
        }
        if (app->settings()->value(QStringLiteral("gopls/usefeatures"), true).toBool() != expectGopls) {
            return "Unexpected language service preference";
        }
        const QDir project = QFileInfo(editor->filePath()).absoluteDir();
        if (!expectGopls) {
            bool started = server->state() != QProcess::NotRunning;
            QObject monitor;
            connect(server, &QProcess::stateChanged, &monitor, [&](QProcess::ProcessState state) {
                started |= state != QProcess::NotRunning;
            });
            const QByteArray formatError = verifyAsyncSaveAll(app, editor, project);
            if (!formatError.isEmpty()) {
                return formatError;
            }
            const QByteArray error = verifyBuildAndRun(app, project, "core old dependency");
            if (started || definition->isEnabled()) {
                return "gopls started with the language service disabled";
            }
            if (!error.isEmpty()) {
                return error;
            }
            app->settings()->setValue(QStringLiteral("litebuild-config/go tool#GoTools"), QStringLiteral("removed-tool"));
            if (!app->fileManager()->openEditor(project.filePath(QStringLiteral("selected_test.go")))) {
                return "Could not open the selected Go test file";
            }
            auto *test = action(app, QStringLiteral("FileTest"));
            if (!test || !test->isEnabled()) {
                return "Test Current File is unavailable";
            }
            test->trigger();
            if (!waitFor([&] {
                return fileContents(project.filePath(QStringLiteral("file-test-result"))) == "selected" && buildFinished(app);
            })) {
                return "Test Current File did not run exactly the tests from the selected file";
            }
            app->editorManager()->setCurrentEditor(editor);
            const QByteArray navigationError = verifyBuildErrorNavigation(app, project);
            if (!navigationError.isEmpty()) {
                return navigationError;
            }
            return verifyTaggedCommand(app, project);
        }
        if (!waitFor([&] { return definition->isEnabled(); })) {
            return "gopls did not initialize";
        }
        const qint64 pid = server->processId();
        if (!pid) {
            return "Could not identify the gopls process";
        }
        auto *complete = action(app, QStringLiteral("CodeComplete"), editor);
        auto *completer = LiteApi::findExtensionObject<LiteApi::ICompleter *>(editor, "LiteApi.ICompleter");
        const auto symbol = QStringLiteral("D\u00e9finition\u4e2d\u6587");
        auto cursor = text->document()->find(symbol);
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
        cursor.setPosition(symbolStart + 3);
        text->setTextCursor(cursor);
        complete->trigger();
        if (completer->completionPrefix() != QStringLiteral("library.") + symbol.left(3)) {
            return "Go completion did not recognize the qualified Unicode prefix";
        }
        if (!waitFor([&] { return completionVisible(completer, symbol); })) {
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
        app->settings()->setValue(QStringLiteral("golangedit/mouseinfo"), false);
        app->settings()->setValue(QStringLiteral("golangedit/mousenavigation"), true);
        QPoint click = text->cursorRect(cursor).center();
        auto *viewport = text->viewport();
        ShownToolTips tips;
        sendMouse(viewport, click, QEvent::MouseMove);
        if (!waitFor([&] { return viewport->cursor().shape() == Qt::PointingHandCursor; })) {
            return "Ctrl-hover did not mark a definition with hover information disabled";
        }
        if (!tips.texts.isEmpty() || QToolTip::isVisible()) {
            return "Ctrl-hover displayed a tooltip with hover information disabled";
        }
        auto *info = action(app, QStringLiteral("ViewInfo"));
        if (!info || !info->isEnabled()) {
            return "Go expression information is unavailable";
        }
        info->trigger();
        if (!waitFor([&] { return !tips.texts.filter(symbol).isEmpty(); })) {
            return "Expression information did not identify the symbol under the cursor. Shown tooltips: "
                + tips.texts.join(" | ").toUtf8();
        }
        QToolTip::hideText();
        if (!waitFor([] { return !QToolTip::isVisible(); })) {
            return "Expression information tooltip did not close";
        }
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
        auto *dependencyText = LiteApi::getPlainTextEdit(dependency);
        const auto declaration = dependencyText ? dependencyText->document()->find(symbol) : QTextCursor();
        if (declaration.isNull() || dependencyText->textCursor().position() != declaration.selectionStart()) {
            return "Go definition did not place the cursor at the declaration after Unicode text";
        }
        auto *back = action(app, QStringLiteral("Backward"));
        if (!back || !back->isEnabled()) {
            return "Navigate Backward unavailable after following a definition";
        }
        back->trigger();
        if (editors->currentEditor() != editor || text->textCursor().position() != symbolStart + 1) {
            return "Navigate Backward did not restore the source position after Unicode text";
        }
        // Click directly, without moving the mouse to resolve a link first.
        LiteApi::getLiteEditor(editor)->clearLink();
        auto receiver = cursor;
        receiver.setPosition(symbolStart - 3);
        text->setTextCursor(receiver);
        click = text->cursorRect(cursor).center();
        if (!viewport->rect().contains(click) || text->cursorForPosition(click).position() != cursor.position()) {
            return "Cross-module symbol is outside the clickable viewport";
        }
        sendMouse(viewport, click, QEvent::MouseButtonPress);
        sendMouse(viewport, click, QEvent::MouseButtonRelease);
        if (!waitFor([&] { return editors->currentEditor() == dependency; })) {
            return "Ctrl-click did not open the cross-module definition with hover disabled";
        }
        back->trigger();
        if (editors->currentEditor() != editor) {
            return "Navigate Backward failed after Ctrl-click";
        }
        click = text->cursorRect(cursor).center();
        app->settings()->setValue(QStringLiteral("golangedit/mousenavigation"), false);
        app->settings()->setValue(QStringLiteral("golangedit/mouseinfo"), true);
        sendMouse(viewport, click, QEvent::MouseMove);
        sendMouse(viewport, click, QEvent::MouseButtonPress);
        sendMouse(viewport, click, QEvent::MouseButtonRelease);
        tips.texts.clear();
        QHelpEvent hover(QEvent::ToolTip, click, viewport->mapToGlobal(click));
        QApplication::sendEvent(viewport, &hover);
        if (!waitFor([&] { return !tips.texts.filter(symbol).isEmpty(); })
            || editors->currentEditor() != editor || viewport->cursor().shape() == Qt::PointingHandCursor) {
            return "Hover-only mode did not show symbol information independently of navigation";
        }
        QToolTip::hideText();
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
        if (qEnvironmentVariableIntValue("LITEIDE_SMOKE_GOPLS_RECOVERY") == 1) {
            return verifyGoplsRecovery(app, mainPath, definition, symbol);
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

};

#include "smoke-ide.moc"
