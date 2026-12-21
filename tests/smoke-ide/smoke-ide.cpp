#include "liteapi/liteapi.h"
#include "litedebugapi/litedebugapi.h"
#include "liteapi/liteids.h"
#include "liteeditorapi/liteeditorapi.h"
#include "litefindapi/litefindapi.h"
#include "liteenvapi/liteenvapi.h"
#include "quickopenapi/quickopenapi.h"
#include "terminalapi/terminalapi.h"
#include "fileutil/fileutil.h"
#include "vterm/vtermwidget.h"
#include "ptyqt/core/ptyqt.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHelpEvent>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPluginLoader>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStackedWidget>
#include <QStringConverter>
#include <QTabBar>
#include <QTableView>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextLayout>
#include <QTimer>
#include <QToolBar>
#include <QToolTip>
#include <QTreeView>
#include <QTreeWidget>
#include <QUrl>
#include <QWidgetAction>
#include <functional>
#include <memory>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <dlfcn.h>
#endif

QByteArray verifyAssistant(LiteApi::IApplication *app);

QByteArray verifyRpc();

static QByteArray verifyBundledQt(LiteApi::IApplication *app)
{
    QString qtCorePath;
#ifdef Q_OS_WIN
    const auto module = GetModuleHandleW(L"Qt6Core.dll");
    if (module) {
        wchar_t path[32768];
        const DWORD size = GetModuleFileNameW(module, path, sizeof(path) / sizeof(path[0]));
        if (size && size < sizeof(path) / sizeof(path[0])) {
            qtCorePath = QString::fromWCharArray(path, size);
        }
    }
#else
    Dl_info module{};
    if (dladdr(reinterpret_cast<const void *>(&qVersion), &module) && module.dli_fname) {
        qtCorePath = QFile::decodeName(module.dli_fname);
    }
#endif
    if (qtCorePath.isEmpty()) return "Could not determine where the archived IDE loaded QtCore";
    const QString resolved = QFileInfo(qtCorePath).canonicalFilePath();
    const QString relative = QDir(app->rootPath()).relativeFilePath(resolved);
    if (resolved.isEmpty() || QDir::isAbsolutePath(relative) || relative.startsWith(QStringLiteral("../"))) {
        return "The archived IDE loaded QtCore outside the package: " + qtCorePath.toUtf8();
    }
    return {};
}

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

// Static dialog helpers run a nested event loop. Wait for the expected widget
// to become modal before responding, including on macOS.
template <typename Dialog, typename Show, typename Respond>
static auto driveModalDialog(Show show, Respond respond)
{
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        if (auto *dialog = qobject_cast<Dialog *>(QApplication::activeModalWidget()))
            respond(dialog);
    });
    QTimer::singleShot(10000, &timer, [] {
        qFatal("Smoke test timed out handling %s", Dialog::staticMetaObject.className());
    });
    timer.start(50);
    return show();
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
        QPluginLoader loader(qEnvironmentVariable("LITEIDE_SMOKE_ORIGINAL_COMPONENT"));
        auto *factory = qobject_cast<LiteApi::IPluginFactory *>(loader.instance());
        auto *component = factory ? factory->createPlugin() : nullptr;
        if (!component) {
            return false;
        }
        component->setParent(this);
        if (!component->load(app)) {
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
            else if (qEnvironmentVariableIsSet("LITEIDE_SMOKE_TERMINAL"))
                error = verifyTerminalTabs(app, editor);
            else if (qEnvironmentVariableIsSet("LITEIDE_SMOKE_PROFILE")) {
                const auto expected = qEnvironmentVariable("LITEIDE_SMOKE_PROFILE");
                app->settings()->setValue("smoke/fallback", true);
                app->settings()->sync();
                if (app->settings()->status() != QSettings::NoError ||
                    QFileInfo(app->settings()->fileName()) != QFileInfo(expected) ||
                    app->settings()->value("gopls/usefeatures", true).toBool())
                    error = "Local reset cleared the user profile or re-imported the legacy profile";
                else if (qEnvironmentVariableIsSet("LITEIDE_SMOKE_SDK"))
                    error = verifyProtectedWrites(app, editor);
            } else if (qEnvironmentVariableIsSet("LITEIDE_ASSISTANT_FIXTURE"))
                error = verifyAssistant(app);
            else
                error = verify(app, editor, expectGopls);
            QFile result(resultPath);
            QByteArray report = error.isEmpty() ? QByteArray("passed\n") : error + '\n';
            if (!error.isEmpty()) {
                auto *service = app->extension()->findObject("LiteApi.IGoplsService");
                if (auto *server = service ? service->findChild<QProcess *>() : nullptr) {
                    report += "gopls working directory: " + server->workingDirectory().toUtf8() + '\n';
                }
                for (auto *output : app->mainWindow()->findChildren<QPlainTextEdit *>()) {
                    if (output->isReadOnly()) {
                        report += output->toPlainText().right(4000).toUtf8() + '\n';
                    }
                }
            }
            const bool written = result.open(QIODevice::WriteOnly) && result.write(report) == report.size();
            if (written && error.isEmpty() && qEnvironmentVariableIsSet("LITEIDE_SMOKE_TERMINAL")) {
                // A regular window close saves the panel layout and the terminal tabs.
                app->mainWindow()->close();
                return;
            }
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

    static QByteArray verifyTerminalTabs(LiteApi::IApplication *app, LiteApi::IEditor *editor)
    {
        auto *terminal = LiteApi::getTerminalManager(app);
        auto *panel = action(app, "ToolWindow_Terminal");
        auto *dock = app->mainWindow()->findChild<QDockWidget *>("side_dock_8");
        auto *tabs = dock ? dock->findChild<QTabBar *>() : nullptr;
        if (!terminal || !panel || !tabs) return "Terminal controls missing";
        const bool opening = qEnvironmentVariable("LITEIDE_SMOKE_TERMINAL") == "open";
        if (opening) {
            const auto project = QFileInfo(editor->filePath()).dir();
            terminal->openDefaultTerminal(project.absoluteFilePath("../library"));
            if (tabs->count() != 1 || tabs->tabText(0) != "library")
                return "Opening a directory started an extra default terminal";
            for (int i = 0; i < 3; ++i) QMetaObject::invokeMethod(terminal, "newTerminal");
            tabs->tabCloseRequested(2);
            QMetaObject::invokeMethod(terminal, "newTerminal");
        }
        if (!panel->isChecked() || tabs->count() != 4 || tabs->tabText(0) != "library")
            return "Opening or restoring the terminal panel changed the expected tabs";
        QSet<QString> titles;
        for (int i = 0; i < tabs->count(); ++i) titles.insert(tabs->tabText(i));
        if (titles.size() != tabs->count()) return "Terminal tabs have duplicate titles";
        if (!opening) {
            int running = 0;
            for (auto *widget : dock->findChildren<QWidget *>()) {
                if (!widget->inherits("VTermWidget")) continue;
                const bool started = static_cast<VTermWidget *>(widget)->isStarted();
                if (started != widget->isVisible()) return "A restored shell did not match its tab visibility";
                if (started) ++running;
            }
            if (running != 1) return "Restoring terminal tabs should start exactly one shell";
        }
        return {};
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

    static QByteArray verifyDiagnosticVersions(LiteApi::IApplication *app, LiteApi::IEditor *editor, QObject *service)
    {
        auto *text = LiteApi::getPlainTextEdit(editor);
        auto *strip = text->childAt(text->viewport()->geometry().topRight() + QPoint(3, 4));
        if (!strip || strip == text->viewport()) return "Could not locate the editor diagnostic strip";

        const auto setting = QStringLiteral("gopls/showdiagnostics");
        const auto option = QStringLiteral("option/gopls");
        app->settings()->setValue(setting, true);
        app->optionManager()->emitApplyOption(option);
        const auto uri = QUrl::fromLocalFile(editor->filePath()).toString(QUrl::FullyEncoded);
        const QJsonObject start{{QStringLiteral("line"), 2}, {QStringLiteral("character"), 0}};
        const QJsonObject range{{QStringLiteral("start"), start}, {QStringLiteral("end"), start}};
        const QJsonArray marker{QJsonObject{{QStringLiteral("range"), range}, {QStringLiteral("severity"), 1},
                                           {QStringLiteral("message"), QStringLiteral("Smoke test Go diagnostic")}}};
        const auto publish = [&](QJsonArray diagnostics, int version = -1) {
            QJsonObject params{{QStringLiteral("uri"), uri}, {QStringLiteral("diagnostics"), diagnostics}};
            if (version >= 0) params.insert(QStringLiteral("version"), version);
            QMetaObject::invokeMethod(service, "notification", Qt::DirectConnection,
                Q_ARG(QString, QStringLiteral("textDocument/publishDiagnostics")), Q_ARG(QJsonValue, QJsonValue(params)));
            return strip->grab().toImage();
        };

        const QImage empty = publish({});
        const QImage visible = publish(marker);
        if (empty == visible) return "A current Go diagnostic did not appear in the editor";
        if (publish({}, 0) != visible) return "A stale Go diagnosis cleared the current diagnostic";
        if (publish({}, 1000000) != visible) return "A future Go diagnosis cleared the current diagnostic";
        if (publish({}) != empty) return "A current Go diagnosis did not clear an obsolete diagnostic";
        for (int version = 1; version <= 32; ++version) {
            if (publish(marker, version) != visible) continue;
            if (publish({}, version) != empty) return "The current version could not clear the Go diagnostic";
            const auto cursor = text->textCursor();
            QTextCursor edit(text->document());
            edit.movePosition(QTextCursor::End);
            edit.insertText(QStringLiteral(" "));
            if (publish(marker, version) != empty) return "An old Go diagnostic became visible after a document edit";
            if (publish(marker, version + 1) != visible || publish({}, version) != visible) {
                return "An old Go diagnosis replaced the diagnostic for the edited document";
            }
            text->undo();
            text->setTextCursor(cursor);

            publish({});
            auto error = text->document()->find(QStringLiteral("panic(err)"));
            if (error.isNull()) return "Could not find the fixture expression for a real Go diagnostic";
            const int errorLine = error.blockNumber();
            error.insertText(QStringLiteral("panic(liteideMissingDiagnosticName)"));
            const auto hasMark = [&] {
                text->setTextCursor(QTextCursor(text->document()));
                const int width = strip->width();
                const int height = text->viewport()->height() - 2 * width;
                const QPoint point(width / 2, width + errorLine * height / text->blockCount());
                sendMouse(strip, point, QEvent::MouseButtonPress, Qt::NoModifier);
                return text->textCursor().blockNumber() == errorLine;
            };
            if (!waitFor(hasMark)) {
                return "gopls did not show the diagnostic from a real unsaved edit";
            }
            text->undo();
            if (!waitFor([&] { return !hasMark(); })) {
                return "gopls did not clear the diagnostic after undo";
            }
            text->setTextCursor(cursor);
            app->settings()->setValue(setting, false);
            app->optionManager()->emitApplyOption(option);
            return {};
        }

        return "A Go diagnostic with the current document version did not appear";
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

    static QByteArray verifyDebugger(LiteApi::IApplication *app, const QDir &project)
    {
        auto *debug = LiteApi::getLiteDebug(app);
        auto *start = action(app, "StartDebug");
        auto *stop = action(app, "StopDebug");
        auto *resume = action(app, "Continue");
        auto *editor = app->editorManager()->currentEditor();
        if (!debug || !start || !stop || !resume || !editor || !start->isEnabled() ||
            resume->isEnabled() || debug->isRunning())
            return "Debugger was not initially idle";
        const auto key = QStringLiteral("go/toolPath/dlv");
        const auto previous = app->settings()->value(key);
        const auto fixture = qEnvironmentVariable("LITEIDE_SMOKE_DLV");
        if (fixture.isEmpty()) return "Missing debugger fixture";
        app->settings()->setValue(key, fixture);
        const auto target = project.filePath(QStringLiteral("debug 目标"));
        int ended = 0;
        QObject observer;
        connect(debug, &LiteApi::ILiteDebug::debugEnd, &observer, [&] { ++ended; });
        debug->startDebug(target, QStringLiteral("\"quoted value\" tail"), project.absolutePath());
        const bool active = waitFor([&] { return ended || (debug->isRunning() && stop->isEnabled()); })
                            && !ended && !start->isEnabled();
        // A Go editor change during a session must leave F5 assigned to Continue alone.
        auto *module = app->fileManager()->openEditor(project.filePath("go.mod"));
        app->editorManager()->setCurrentEditor(editor);
        const bool exclusive = module && !start->isEnabled() && resume->isEnabled();
        if (module) app->editorManager()->closeEditor(module);
        const bool idle = waitFor([&] { return ended && !debug->isRunning(); });
        if (previous.isValid()) app->settings()->setValue(key, previous);
        else app->settings()->remove(key);
        if (!exclusive || resume->isEnabled()) return "Start and Continue did not exclusively own F5";
        if (!active || !idle || ended != 1 || !start->isEnabled() || stop->isEnabled())
            return "Debugger did not return to idle exactly once after a server error";
        if (fileContents(project.filePath("debug-args")) != target.toUtf8() + "\n--\nquoted value\ntail")
            return "Debugger lost the executable path or argument boundaries";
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

    static QByteArray verifySaveActions(LiteApi::IApplication *app, LiteApi::IEditor *editor, const QDir &project)
    {
        auto *save = action(app, "SaveFile");
        auto *saveAll = action(app, "SaveAllFiles");
        auto *bar = app->actionManager()->loadToolBar(ID_TOOLBAR_STD);
        if (!save || !saveAll || !bar || !bar->actions().contains(save) || !bar->actions().contains(saveAll))
            return "The standard toolbar does not share the save actions";
        const auto enabled = [&](bool current, bool any) {
            return save->isEnabled() == current && saveAll->isEnabled() == any;
        };
        if (!enabled(false, false)) return "Save actions enabled with no pending edits";
        auto *other = app->fileManager()->openEditor(project.filePath("notes.txt"));
        auto *text = LiteApi::getPlainTextEdit(other);
        if (!text || !enabled(false, false)) return "Opening a clean document enabled Save All";
        auto *lf = action(app, "LineEndingUnix", other);
        auto *crlf = action(app, "LineEndingWindow", other);
        if (!lf || !crlf || lf->isChecked() == crlf->isChecked()) return "Unexpected line ending selection";
        auto *original = lf->isChecked() ? lf : crlf;
        auto *alternate = original == lf ? crlf : lf;
        const auto disk = fileContents(other->filePath());
        alternate->trigger();
        if (!enabled(true, true) || fileContents(other->filePath()) != disk)
            return "Changing line endings must only mark the document modified";
        text->insertPlainText("temporary");
        text->undo();
        if (!enabled(true, true)) return "Undoing text edits discarded a pending line ending change";
        original->trigger();
        if (!enabled(false, false)) return "Reverting line endings left the document modified";
        alternate->trigger();
        if (!other->save() || !enabled(false, false) ||
            fileContents(other->filePath()).contains("\r\n") != (alternate == crlf))
            return "Explicit save did not commit the line ending change";
        original->trigger();
        if (!other->save() || fileContents(other->filePath()) != disk || !enabled(false, false))
            return "Saving the original line endings did not restore the document";
        text->insertPlainText("changed");
        alternate->trigger();
        if (!enabled(true, true) || fileContents(other->filePath()) != disk)
            return "Changing line endings saved pending text edits";
        original->trigger();
        if (!enabled(true, true)) return "Editing the current document did not enable both save actions";
        other->setReadOnly(true);
        if (!enabled(false, false)) return "A read-only document enabled saving";
        other->setReadOnly(false);
        if (!enabled(true, true)) return "Restoring write access did not re-enable saving";

        auto *editors = app->editorManager();
        editors->setCurrentEditor(editor);
        if (!enabled(false, true)) return "A background edit must only enable Save All";
        const auto title = app->mainWindow()->windowTitle();
        text->undo();
        if (!enabled(false, false)) return "Undoing the last background edit left Save All enabled";
        text->redo();
        if (!enabled(false, true) || app->mainWindow()->windowTitle() != title)
            return "A background edit changed the active document's save state or title";
        const bool closed = driveModalDialog<QMessageBox>([&] { return editors->closeEditor(other); },
            [](QMessageBox *dialog) { dialog->button(QMessageBox::No)->click(); });
        if (!closed || !enabled(false, false)) return "Discarding the last background edit left Save All enabled";
        return {};
    }

    static QByteArray verifyAsyncSaveAll(LiteApi::IApplication *app, LiteApi::IEditor *editor, const QDir &project)
    {
        const QString valuePath = project.filePath(QStringLiteral("value.go"));
        auto *secondary = app->fileManager()->openEditor(valuePath);
        auto *mainText = LiteApi::getPlainTextEdit(editor);
        auto *valueText = LiteApi::getPlainTextEdit(secondary);
        auto *saveAll = action(app, QStringLiteral("SaveAllFiles"));
        if (!mainText || !valueText || !saveAll) {
            return "Could not open both Go documents for asynchronous Save All";
        }
        const auto original = fileContents(valuePath);
        const auto literal = QStringLiteral("left\u00a0right").toUtf8();
        valueText->moveCursor(QTextCursor::End);
        valueText->insertPlainText("// edit\n");
        if (!original.contains(literal) || !secondary->save() || saveAll->isEnabled() ||
            fileContents(valuePath) != original + (original.contains("\r\n") ? "// edit\r\n" : "// edit\n"))
            return "Saving an unrelated edit changed a Go literal or line endings, or left Save All enabled";
        mainText->setPlainText(mainText->toPlainText().replace(QStringLiteral("func main() {"),
                                                             QStringLiteral("func main(){")));
        valueText->setPlainText(QStringLiteral("package main\nconst _=\"left\u00a0right\"\nfunc value()string{return \"core \"}\n"));
        mainText->document()->setModified(true);
        valueText->document()->setModified(true);
        app->settings()->setValue(QStringLiteral("golangfmt/syncfmt"), false);
        app->optionManager()->emitApplyOption(QStringLiteral("option/golangfmt"));
        if (!saveAll->isEnabled()) return "Save All did not become available after editing two files";
        saveAll->trigger();
        if (!waitFor([&] {
            return !saveAll->isEnabled() && fileContents(editor->filePath()).contains("func main() {") &&
                   fileContents(valuePath).contains("func value() string { return \"core \" }");
        })) {
            return "Asynchronous Save All dropped a Go formatting request";
        }
        if (!fileContents(valuePath).contains(literal) || !LiteApi::getTextEditor(secondary)->utf8Data().contains(literal))
            return "Formatting or saving changed a non-breaking space inside a Go literal";
        app->editorManager()->setCurrentEditor(editor);
        return {};
    }

    static QByteArray verifyBuildErrorNavigation(LiteApi::IApplication *app, const QDir &project)
    {
        const auto result = project.filePath(QStringLiteral("run result \U0001F680.txt"));
        if (QFileInfo::exists(result) && !QFile::remove(result))
            return "Could not reset the result before testing a failed build";
        const auto fileName = QStringLiteral("\u5931\u8d25 \u6587\u4ef6.go");
        const auto path = project.filePath(fileName);
        const auto sourceLine = QStringLiteral("\t_ = \"\u4e2d\"; _ = missingName");
        {
            QFile file(path);
            const QByteArray source = "package main\n\nfunc broken() {\n" + sourceLine.toUtf8() + "\n}\n";
            if (!file.open(QIODevice::WriteOnly) || file.write(source) != source.size()) {
                return "Could not create the Go compiler error fixture";
            }
        }
        const auto stdoutLine = QStringLiteral("\u5b8c\u6574\u8f93\u51fa");
        const auto splitDiagnostic = QDir::toNativeSeparators(path) + QStringLiteral(":3:6: split diagnostic");
        auto *build = app->extension()->findObject(QStringLiteral("LiteApi.ILiteBuild"));
        auto *process = build ? build->findChild<QProcess *>(Qt::FindDirectChildrenOnly) : nullptr;
        if (!process) return "Could not observe the build output streams";
        QObject monitor;
        const auto outputConnection = connect(process, &QProcess::started, &monitor, [&] {
            if (process->arguments().value(0) != QStringLiteral("build")) return;
            const auto send = [process](const QByteArray &bytes, bool error) {
                QMetaObject::invokeMethod(process, "extOutput", Qt::DirectConnection,
                                          Q_ARG(QByteArray, bytes), Q_ARG(bool, error));
            };
            const QByteArray output = stdoutLine.toUtf8();
            const QByteArray diagnostic = splitDiagnostic.toUtf8();
            const auto split = diagnostic.indexOf(fileName.toUtf8()) + 1;
            send(diagnostic.left(split), true);
            send(output.left(1), false);
            send(diagnostic.mid(split) + '\r', true);
            send(output.mid(1) + "\r\n", false);
            send("\n", true);
            send("last line without newline", false);
        });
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
        if (QFileInfo::exists(result)) return "A failed build started the previous executable";
        const auto contents = output->toPlainText().split(u'\n');
        if (!contents.contains(stdoutLine) || !contents.contains(splitDiagnostic) ||
            !contents.contains(QStringLiteral("last line without newline"))) {
            return "Build output did not preserve split UTF-8, interleaved streams and the final line";
        }
        disconnect(outputConnection);

        // Retained diagnostics must navigate using the original build's directory.
        const auto autoClear = QStringLiteral("litebuild/outputautoclear");
        app->settings()->setValue(autoClear, false);
        app->optionManager()->emitApplyOption(QStringLiteral("option/litebuild"));
        const QByteArray nextBuildError = verifyTaggedCommand(app, project);
        if (!nextBuildError.isEmpty()) return nextBuildError;
        diagnostic = output->document()->find(fileName + QStringLiteral(":4:"));
        if (diagnostic.isNull()) return "The next build discarded output that should have been kept";
        if (!QMetaObject::invokeMethod(output, "dbclickEvent", Q_ARG(QTextCursor, diagnostic))) {
            return "Could not open the compiler diagnostic from build output";
        }
        auto *current = app->editorManager()->currentEditor();
        const auto *text = current ? LiteApi::getPlainTextEdit(current) : nullptr;
        if (!text || QFileInfo(current->filePath()) != QFileInfo(path) || text->textCursor().blockNumber() != 3) {
            return "Build output did not navigate to the Go error in the Unicode filename";
        }
        if (text->textCursor().positionInBlock() != sourceLine.indexOf(QStringLiteral("missingName"))) {
            return "Go build output did not translate the UTF-8 column to the editor position";
        }
        const auto splitCursor = output->document()->find(splitDiagnostic);
        QMetaObject::invokeMethod(output, "dbclickEvent", Q_ARG(QTextCursor, splitCursor));
        if (text->textCursor().blockNumber() != 2 || text->textCursor().positionInBlock() != 5) {
            return "Split diagnostic did not navigate to its absolute path, line and column";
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
        auto *install = widget ? widget->findChild<QPushButton *>(QStringLiteral("installButton")) : nullptr;
        auto *hint = widget ? widget->findChild<QLabel *>(QStringLiteral("recoveryLabel")) : nullptr;
        auto *path = widget ? widget->findChild<QLineEdit *>(QStringLiteral("executablePath")) : nullptr;
        if (!retry || !install || !hint || !path) {
            return "Code Assistance has no gopls recovery controls";
        }
        option->load();
        if (!retry->isHidden() || !hint->isHidden()) {
            return "Code Assistance showed recovery before gopls failed";
        }

        const QString program = qEnvironmentVariable("LITEIDE_SMOKE_GOPLS_PATH");
        const QString saved = program + QStringLiteral(".smoke-backup");
        if (program.isEmpty() || !QFile::rename(program, saved)) {
            return "Could not stage the external gopls for the recovery test";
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
            return "Could not restore the external gopls after the recovery test";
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

        QTemporaryDir tools(QDir::temp().filePath(QStringLiteral("Custom Go tools-XXXXXX")));
        const QString custom = tools.filePath(QFileInfo(program).fileName());
        QObject *service = app->extension()->findObject("LiteApi.IGoplsService");
        QProcess *server = service ? service->findChild<QProcess *>() : nullptr;
        if (!tools.isValid() || !QFile::copy(program, custom) || !server ||
            !app->fileManager()->openEditor(mainPath)) {
            return "Could not prepare the custom gopls path test";
        }
        const auto applyPath = [&](const QString &value) {
            path->setText(value);
            option->save();
            app->optionManager()->emitApplyOption(type);
        };
        const auto running = [&](const QString &expected) {
            return server->state() == QProcess::Running && definition->isEnabled() &&
                   QFileInfo(server->program()).canonicalFilePath() == QFileInfo(expected).canonicalFilePath();
        };
        applyPath(custom);
        if (!waitFor([&] { return running(custom); })) {
            return "Applying a custom executable did not restart gopls";
        }
        applyPath(tools.filePath(QStringLiteral("missing")));
        if (!waitFor([&] { return server->state() == QProcess::NotRunning && !definition->isEnabled(); }) ||
            hint->isHidden() || !install->isHidden()) {
            return "An invalid gopls path did not disable the service or showed the installer";
        }
        applyPath({});
        return waitFor([&] { return running(program); }) ? QByteArray() : QByteArray("Clearing the custom gopls path did not restore automatic detection");
    }

    static QByteArray verifyWorkspaceEdits(QObject *service, LiteApi::IEditor *editor, QPlainTextEdit *text)
    {
        QTemporaryDir dir;
        QFile disk(dir.filePath("unicode.go"));
        const QByteArray original = QByteArray::fromHex("efbbbf") +
            QStringLiteral("// \U0001F600\u00E9\r\npackage main\r\n").toUtf8();
        if (!dir.isValid() || !disk.open(QIODevice::WriteOnly) || disk.write(original) != original.size())
            return "Could not prepare workspace edit fixture";
        disk.close();

        const auto position = [](int column) { return QJsonObject{{"line", 0}, {"character", column}}; };
        const auto edit = [&](int first, int last, const QString &replacement) {
            return QJsonObject{{"range", QJsonObject{{"start", position(first)}, {"end", position(last)}}},
                               {"newText", replacement}};
        };
        const auto request = [&](const QJsonObject &workspace) {
            return QMetaObject::invokeMethod(service, "serverRequest", Qt::DirectConnection, Q_ARG(int, 1),
                Q_ARG(QString, QStringLiteral("workspace/applyEdit")),
                Q_ARG(QJsonValue, QJsonValue(QJsonObject{{"edit", workspace}})));
        };
        const auto openUri = QUrl::fromLocalFile(editor->filePath()).toString();
        const auto diskUri = QUrl::fromLocalFile(disk.fileName()).toString();
        const auto originalBuffer = text->toPlainText();
        const auto bufferChange = QJsonArray{edit(0, 0, "// staged\n")};
        const auto requestBoth = [&](const QJsonObject &diskEdit) {
            return request(QJsonObject{{"documentChanges", QJsonArray{
                QJsonObject{{"textDocument", QJsonObject{{"uri", openUri}}}, {"edits", bufferChange}},
                QJsonObject{{"textDocument", QJsonObject{{"uri", diskUri}}}, {"edits", QJsonArray{diskEdit}}}
            }}});
        };
        if (!requestBoth(edit(4, 5, "split")) || text->toPlainText() != originalBuffer ||
            fileContents(disk.fileName()) != original)
            return "An invalid UTF-16 edit was applied or left partial changes";
        if (!request(QJsonObject{{"documentChanges", QJsonArray{QJsonObject{
                {"textDocument", QJsonObject{{"uri", openUri}, {"version", 1001}}}, {"edits", bufferChange}}}}}) ||
            text->toPlainText() != originalBuffer)
            return "An edit for a stale document version was applied";

        editor->setReadOnly(true);
        const bool readOnlyRejected = requestBoth(edit(3, 6, "word")) &&
            text->toPlainText() == originalBuffer && fileContents(disk.fileName()) == original;
        editor->setReadOnly(false);
        if (!readOnlyRejected) return "An edit touched a read-only buffer or a second file";

        const QByteArray truncated = original + QByteArray::fromHex("e381");
        if (!disk.open(QIODevice::WriteOnly) || disk.write(truncated) != truncated.size())
            return "Could not prepare a truncated Go source file";
        disk.close();
        if (!requestBoth(edit(3, 6, "word")) || fileContents(disk.fileName()) != truncated ||
            text->toPlainText() != originalBuffer)
            return "Workspace edit corrupted truncated UTF-8 or modified a second document";
        if (!disk.open(QIODevice::WriteOnly) || disk.write(original) != original.size())
            return "Could not restore a Go source file";
        disk.close();

        const auto expected = QByteArray::fromHex("efbbbf") + "// word\r\n// added\r\npackage main\r\n";
        if (!requestBoth(edit(3, 6, "word\n// added")) || text->toPlainText() != "// staged\n" + originalBuffer ||
            fileContents(disk.fileName()) != expected)
            return "Workspace edits did not preserve Unicode offsets, BOM or CRLF";
        text->undo();
        if (text->toPlainText() != originalBuffer)
            return "Workspace edits could not be undone as one operation";
        return {};
    }

#ifndef Q_OS_WIN
    static QByteArray verifyUnixTerminal()
    {
        QTemporaryDir dir;
        if (!dir.isValid()) return "Could not create terminal working directory";
        std::unique_ptr<IPtyProcess> process(PtyQt::createPtyProcess());
        int starts = 0;
        QByteArray output;
        QObject observer;
        connect(process.get(), &IPtyProcess::started, &observer, [&] { ++starts; });
        const QStringList env{"PATH=/usr/bin:/bin", "LC_ALL=C"};
        if (process->startProcess("/bin/sh", {}, dir.filePath("missing"), env, 80, 24) ||
            starts || process->pid() || process->lastError().isEmpty())
            return "A failed terminal launch was reported as successful";

        const QStringList args{"-c", "stty raw -echo || exit 2; printf READY; exec /bin/cat"};
        if (!process->startProcess("/bin/sh", args, dir.path(), env, 80, 24) ||
            starts != 1 || process->pid() <= 0)
            return "Could not restart the terminal after a failed launch";
        connect(process->notifier(), &QIODevice::readyRead, &observer, [&] { output += process->readAll(); });
        if (!waitFor([&] { return output == "READY"; })) return "Terminal did not enter raw mode";
        output.clear();
        // Fill the PTY before returning to the event loop, then append a second write.
        QByteArray payload(512 * 1024 - 3, Qt::Uninitialized);
        for (qsizetype i = 0; i < payload.size(); ++i) payload[i] = char('A' + i % 26);
        if (process->write(payload) != payload.size() || process->write("END") != 3 ||
            !waitFor([&] { return output.size() >= payload.size() + 3; }) || output != payload + "END")
            return "The terminal lost or reordered buffered input";
        if (!process->kill() || process->pid() || process->write("closed") != -1)
            return "A closed terminal still accepted input";

        output.clear();
        if (!process->startProcess("/bin/sh", {"-c", "printf done"}, dir.path(), env, 80, 24) ||
            !waitFor([&] { return !process->pid(); }) || starts != 2 || output != "done")
            return "Terminal exit lost the last output or failed to reset the process";
        return {};
    }
#endif

    static QByteArray verifyFileIdentity()
    {
        QTemporaryDir dir;
        if (!dir.isValid()) return "Could not create a file identity fixture";
        const auto target = dir.filePath(QStringLiteral("Go Source.go"));
        const auto other = dir.filePath(QStringLiteral("Other.go"));
        const QString root = dir.filePath(QStringLiteral("Go SDK 中文"));
        if (!QDir().mkpath(root) ||
            !FileUtil::isUnderDirectory(root + "/src/main.go", root + '/') ||
            FileUtil::isUnderDirectory(root + "-backup/main.go", root) ||
            FileUtil::isUnderDirectory(root + "/../main.go", root) ||
            FileUtil::isUnderDirectory(target, QString())) {
            return "GOROOT protection ignored path boundaries";
        }
        QProcessEnvironment env;
#ifdef Q_OS_WIN
        const auto tool = root + QStringLiteral("/Sample.EXE");
        env.insert("PATH", "  \"" + QDir::toNativeSeparators(root) + "\"  ");
        env.insert("PATHEXT", "EXE;.CMD");
#else
        const auto tool = root + QStringLiteral("/Sample");
        env.insert("PATH", root);
#endif
        if (!QFile::copy(QCoreApplication::applicationFilePath(), tool) ||
            !FileUtil::compareFile(FileUtil::lookPath("Sample", env), tool) ||
            !FileUtil::compareFile(FileUtil::lookPath(tool, env), tool) ||
            !FileUtil::compareFile(FileUtil::lookPathInDir(QFileInfo(tool).fileName(), root), tool) ||
            !FileUtil::compareFile(FileUtil::lookPathInDir(tool, dir.path()), tool) ||
            !FileUtil::lookPath("missing/Sample", env).isEmpty()) {
            return "Executable lookup failed with spaces, case or explicit paths";
        }
#ifdef Q_OS_WIN
        if (!FileUtil::isUnderDirectory(tool, root.toUpper()) ||
            !QDir().mkdir(root + "/Directory.EXE") || !FileUtil::lookPath("Directory", env).isEmpty())
            return "Windows tool lookup or case-insensitive directory matching failed";
#else
        QProcessEnvironment isolated;
        if (!FileUtil::lookPath("sh", isolated).isEmpty()) return "Missing PATH inherited the IDE's PATH";
        isolated.insert("PATH", ":");
        if (!FileUtil::lookPath("sh", isolated).isEmpty()) return "Empty PATH entries inherited the IDE's PATH";
        const auto padded = root + ' ';
        isolated.insert("PATH", padded);
        if (!QDir().mkdir(padded) || !QFile::copy(tool, padded + "/Sample") ||
            !FileUtil::compareFile(FileUtil::lookPath("Sample", isolated), padded + "/Sample"))
            return "Unix PATH lookup stripped a significant trailing space";
        const auto linked = dir.filePath(QStringLiteral("Linked SDK"));
        if (!QFile::link(root, linked) || !FileUtil::isUnderDirectory(linked + "/Sample", root) ||
            !FileUtil::isUnderDirectory(linked + "/new/sub/file.go", root) ||
            !QFile::setPermissions(tool, QFile::ReadOwner) || !FileUtil::lookPath("Sample", env).isEmpty())
            return "Unix tool permissions or symlink resolution failed";
#endif
        if (FileUtil::compareFile(target, other) ||
            !FileUtil::compareFile(target, dir.filePath(QStringLiteral("./Go Source.go")))) {
            return "File identity did not distinguish missing paths or normalize equivalent spellings";
        }
        {
            QFile file(target);
            if (!file.open(QIODevice::WriteOnly)) return "Could not prepare the file identity fixture";
        }
#ifdef Q_OS_WIN
        const auto alias = dir.filePath(QStringLiteral("go source.GO"));
#else
        const auto alias = dir.filePath(QStringLiteral("Go Link.go"));
        if (!QFile::link(target, alias)) return "Could not create the file identity symlink";
#endif
        if (!FileUtil::compareFile(target, alias) || FileUtil::compareFile(target, alias, false)) {
            return "File comparison lost the distinction between physical identity and path spelling";
        }
        return {};
    }

    static QByteArray verifyProtectedWrites(LiteApi::IApplication *app, LiteApi::IEditor *editor)
    {
        const QDir project = QFileInfo(editor->filePath()).absoluteDir();
        const QDir sdk(project.filePath("SDK"));
        if (!FileUtil::compareFile(sdk.path(), qEnvironmentVariable("LITEIDE_SMOKE_SDK")))
            return "Unexpected temporary SDK";
        app->settings()->setValue(LiteApi::GoRootSourceReadOnly, true);
        app->optionManager()->emitApplyOption("option/golangedit");
        if (!waitFor([&] { return FileUtil::compareFile(LiteApi::readOnlyGoRoot(app), sdk.path()); }))
            return "The temporary SDK was not selected";

        const auto source = editor->filePath();
        const auto target = sdk.filePath("matches.txt");
        const auto original = fileContents(target);
        auto *env = LiteApi::getEnvManager(app);
        const auto response = sdk.filePath("env.json");
        if (!QFile::rename(response, response + ".bak")) return "Could not simulate a failed go env";
        bool failed = false;
        QObject observer;
        connect(env->currentEnv(), &LiteApi::IEnv::goenvError, &observer, [&] { failed = true; });
        env->reloadCurrentEnv();
        auto *pending = app->fileManager()->openEditor(target);
        if (!pending || !pending->isReadOnly()) return "Opening an SDK file during refresh lost protection";
        if (!waitFor([&] { return failed; }) || !pending->isReadOnly() ||
            !LiteApi::getGoEnvironment(app).value("GOROOT").isEmpty())
            return "Failed go env lost SDK protection or leaked a stale GOROOT into builds";
        app->editorManager()->closeEditor(pending);
        const auto link = project.filePath("SDK link");
        const auto dangling = project.filePath("linked.go");
        const auto missing = sdk.filePath("new.go");
        if (original.isEmpty() || !QFile::link(sdk.path(), link) || !QFile::link(missing, dangling))
            return "Could not create temporary SDK links";
        for (const auto &path : QStringList{target, dangling, link + "/new.go"}) {
            if (editor->saveAs(path) || QFileInfo::exists(missing) ||
                fileContents(target) != original || editor->filePath() != source)
                return "Save As did not reject a protected SDK path: " + path.toUtf8();
        }
        auto *locked = app->fileManager()->openEditor(target);
        const auto copy = project.filePath("copy.txt");
        if (!locked || !locked->isReadOnly() || !locked->saveAs(copy) || locked->isReadOnly() ||
            fileContents(copy) != original)
            return "Could not copy a protected source to an editable file";
        app->editorManager()->closeEditor(locked);
        const auto error = verifyFileSearch(app, sdk, true);
        if (!error.isEmpty()) return error;
        if (!QFile::rename(response + ".bak", response)) return "Could not restore go env";
        env->reloadCurrentEnv();
        if (!waitFor([&] { return FileUtil::compareFile(LiteApi::getGoEnvironment(app).value("GOROOT"), sdk.path()); }))
            return "Go environment did not recover";
        return {};
    }

    static bool verifyBuildConfiguration(LiteApi::IApplication *app, const QString &directory)
    {
        const QString key = "litebuild-custom/" + directory + "#TargetArgs";
        for (bool reopen : {false, true}) {
            bool valid = false;
            driveModalDialog<QDialog>([&] {
                if (reopen)
                    app->optionManager()->exec("option/buildconfig");
                else
                    action(app, "Config")->trigger();
            }, [&](QDialog *dialog) {
                auto *path = dialog->findChild<QLabel *>("buildFileLabel");
                auto *table = dialog->findChild<QTableView *>("customTableView");
                auto *tree = dialog->findChild<QTreeWidget *>("navigation");
                auto *page = tree ? tree->currentItem() : nullptr;
                auto *buttons = dialog->findChild<QDialogButtonBox *>("buttonBox", Qt::FindDirectChildrenOnly);
                if (!path || path->text() != directory || !table || !table->isVisible() || !buttons ||
                    !page || !page->parent()) {
                    dialog->reject();
                    return;
                }
                auto *category = page->parent();
                const auto clickItem = [tree](QTreeWidgetItem *item) {
                    const auto point = tree->visualItemRect(item).center();
                    sendMouse(tree->viewport(), point, QEvent::MouseButtonPress, Qt::NoModifier);
                    sendMouse(tree->viewport(), point, QEvent::MouseButtonRelease, Qt::NoModifier);
                };
                clickItem(category);
                auto *stack = dialog->findChild<QStackedWidget *>("stackedWidget", Qt::FindDirectChildrenOnly);
                if (tree->currentItem() != category || !category->isExpanded() || table->isVisible() ||
                    !stack || !stack->currentWidget() || stack->currentWidget()->findChild<QWidget *>()) {
                    dialog->reject();
                    return;
                }
                clickItem(page);
                if (tree->currentItem() != page || !table->isVisible()) {
                    dialog->reject();
                    return;
                }
                auto *model = table->model();
                for (int row = 0; row < model->rowCount(); ++row) {
                    if (table->isRowHidden(row)) continue;
                    for (int column : {0, 2}) {
                        const auto text = model->index(row, column).data().toString();
                        if (table->columnWidth(column) < table->fontMetrics().horizontalAdvance(text)) {
                            dialog->reject();
                            return;
                        }
                    }
                }
                for (int row = 0; row < model->rowCount(); ++row) {
                    if (model->index(row, 0).data(Qt::UserRole + 1) != "TargetArgs") continue;
                    const auto args = model->index(row, 1);
                    if (reopen) {
                        valid = args.data().toString() == "applied";
                        model->setData(args, QString());
                        buttons->button(QDialogButtonBox::Ok)->click();
                    } else {
                        model->setData(args, "applied");
                        buttons->button(QDialogButtonBox::Apply)->click();
                        valid = app->settings()->value(key).toString() == "applied";
                        model->setData(args, "discarded");
                        buttons->button(QDialogButtonBox::Cancel)->click();
                    }
                    return;
                }
                dialog->reject();
            });
            if (!valid) return false;
        }
        return app->settings()->value(key).toString().isEmpty();
    }

    static QByteArray verifyFileSearch(LiteApi::IApplication *app, const QDir &project, bool protectedSdk = false)
    {
        auto *manager = LiteApi::getFileSearchManager(app);
        auto *search = manager ? manager->findFileSearch(QStringLiteral("search/filesystem")) : nullptr;
        if (!search) return "File search implementation unavailable";
        QCheckBox *regex = nullptr;
        for (auto *box : search->widget()->findChildren<QCheckBox *>()) {
            if (box->text() == QStringLiteral("Regular expression")) regex = box;
        }
        if (!regex) return "File search regular expression option unavailable";

        QObject observer;
        bool finished = false;
        QList<LiteApi::FileSearchResult> results;
        connect(search, &LiteApi::IFileSearch::findResult, &observer, [&](const auto &result) {
            results.append(result);
        });
        connect(search, &LiteApi::IFileSearch::findFinished, &observer, [&](bool) { finished = true; });
        const auto run = [&](const QString &pattern, bool useRegex, const QString &filter = QStringLiteral("matches.txt")) {
            finished = false;
            results.clear();
            regex->setChecked(useRegex);
            manager->showFileSearch(pattern, filter, project.absolutePath());
            search->start();
            return waitFor([&] { return finished; });
        };
        if (!run(QStringLiteral("foo.bar"), false) || results.size() != 1 || results.first().col != 0) {
            return "Literal file search did not treat the dot as text";
        }
        if (!run(QStringLiteral("(?=foo)|\\bcaf\\w+\\b"), true) || results.size() != 1 ||
            results.first().col != 16 || results.first().len != 4) {
            return "Regular expression search did not continue past empty matches or match Unicode words";
        }
        regex->setChecked(false);

        const QString target = project.filePath(QStringLiteral("replace-utf16.txt"));
        const QString unrelated = project.filePath(QStringLiteral("untouched.txt"));
        const auto write = [](const QString &path, const QByteArray &data) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush();
        };
        const auto utf16 = [](const QString &text) {
            QStringEncoder encode(QStringConverter::Utf16LE, QStringConverter::Flag::WriteBom);
            return QByteArray(encode(text));
        };
        const QString fixture = QStringLiteral("\U0001f600 token token\r\nsecond\nlast\r\n");
        if (!write(target, utf16(fixture)) || !write(unrelated, "original\n")) {
            return "Could not prepare the file replacement fixtures";
        }
        auto *unrelatedEditor = app->fileManager()->openEditor(unrelated);
        auto *unrelatedView = LiteApi::getPlainTextEdit(unrelatedEditor);
        if (!unrelatedView) return "Could not open the unrelated editor";
        if (!protectedSdk) {
            unrelatedView->insertPlainText(QStringLiteral("unsaved "));
            if (!run("unsaved", false, "untouched.txt") || results.size() != 1 ||
                results.first().lineText != "unsaved original" || fileContents(unrelated) != "original\n" ||
                !unrelatedEditor->isModified())
                return "File search did not use unsaved editor contents without writing to disk";
            unrelatedView->selectAll();
            unrelatedView->insertPlainText("");
            if (!run("original", false, "untouched.txt") || !results.isEmpty())
                return "Search fell back to disk when the editor was empty";
            unrelatedView->undo();
        }
        if (!run(QStringLiteral("token"), false, QStringLiteral("replace-utf16.txt")) || results.size() != 2) {
            return "File search did not find both matches in the UTF-16 file";
        }
        if (!protectedSdk && (fileContents(unrelated) != "original\n" || !unrelatedEditor->isModified()))
            return "File search saved an editor excluded by the filter";
        QWidget *resultWidget = nullptr;
        for (auto *widget : app->mainWindow()->findChildren<QWidget *>()) {
            if (widget->inherits("Find::Internal::SearchResultWidget")) {
                resultWidget = widget;
                break;
            }
        }
        if (!resultWidget || !QMetaObject::invokeMethod(resultWidget, "showReplaceMode")) {
            return "Could not enter file replacement mode";
        }
        auto *replacement = resultWidget->findChild<QLineEdit *>();
        if (!replacement) return "File replacement input is missing";
        replacement->setText(QStringLiteral("changed"));
        const auto submit = [&] { return QMetaObject::invokeMethod(resultWidget, "handleReplaceButton"); };
        if (protectedSdk) {
            bool warned = false;
            const bool submitted = driveModalDialog<QMessageBox>(submit, [&](QMessageBox *dialog) {
                warned = dialog->text().contains(target);
                dialog->accept();
            });
            if (!submitted || !warned || fileContents(target) != utf16(fixture))
                return "Replacement did not reject a closed SDK file";
            app->editorManager()->closeEditor(unrelatedEditor);
            return {};
        }
        if (!submit()) return "Could not submit the file replacement";
        QString expected = fixture;
        expected.replace(QStringLiteral("token"), QStringLiteral("changed"));
        const auto actual = fileContents(target);
        if (actual != utf16(expected)) {
            return "File replacement did not preserve UTF-16, the BOM, and mixed line endings: " + actual.toHex();
        }
        if (fileContents(unrelated) != "original\n" || !unrelatedEditor->isModified()) {
            return "File replacement saved an unrelated editor";
        }
        unrelatedView->document()->setModified(false);
        app->editorManager()->closeEditor(unrelatedEditor);
        return {};
    }

    static QByteArray verifyLegacyEncodingSave(LiteApi::IApplication *app, LiteApi::IEditor *goEditor, const QDir &project)
    {
        const QString path = project.filePath(QStringLiteral("latin1.html"));
        const QByteArray original = fileContents(path);
        auto *editor = app->fileManager()->openEditor(path);
        auto *view = LiteApi::getPlainTextEdit(editor);
        if (!view || view->toPlainText() != QString::fromLatin1(original).replace("\r\n", "\n") || editor->isReadOnly()) {
            return "Could not open the editable Latin-1 fixture";
        }
        view->moveCursor(QTextCursor::End);
        const auto unencodable = QString::fromUtf8(u8"中");
        view->insertPlainText(unencodable);
        auto *editors = app->editorManager();
        if (editors->saveEditor(editor) || editors->saveAllEditors() ||
            fileContents(path) != original || !editor->isModified() ||
            !view->toPlainText().endsWith(unencodable)) {
            return "Saving unencodable text changed the Latin-1 file or cleared the editor changes";
        }
        if (!action(app, "SaveFile")->isEnabled() || !action(app, "SaveAllFiles")->isEnabled())
            return "A failed save disabled retrying the unsaved document";
        bool confirmedSave = false;
        const auto confirmSave = [&](QMessageBox *prompt) {
            if (auto *save = prompt->button(QMessageBox::Save)) {
                confirmedSave = true;
                save->click();
            }
        };
        const bool closed = driveModalDialog<QMessageBox>([&] { return editors->closeEditor(editor); }, confirmSave);
        if (closed || !confirmedSave || editors->findEditor(path, true) != editor ||
            !editor->isModified() || !view->toPlainText().endsWith(unencodable)) {
            return "Closing a document after a failed save discarded its unsaved changes";
        }

        editors->setCurrentEditor(goEditor);
        auto *build = action(app, QStringLiteral("BuildAndRun"));
        auto *builder = app->extension()->findObject(QStringLiteral("LiteApi.ILiteBuild"));
        auto *process = builder ? builder->findChild<QProcess *>(Qt::FindDirectChildrenOnly) : nullptr;
        if (!build || !build->isEnabled() || !process) {
            return "Could not check that a failed save stops Build and Run";
        }
        const auto pid = process->processId();
        QPlainTextEdit *output = nullptr;
        if (!pid || !waitFor([&] {
            for (auto *widget : app->mainWindow()->findChildren<QPlainTextEdit *>()) {
                if (widget->toPlainText().contains("active-run-marker") && !widget->toPlainText().contains("println(")) {
                    output = widget;
                    return true;
                }
            }
            return false;
        })) return "Could not observe the previous run before testing a failed save";
        const auto previous = output->toPlainText();
        QEventLoop events;
        connect(process, &QProcess::stateChanged, &events, &QEventLoop::quit);
        QTimer::singleShot(600, &events, &QEventLoop::quit);
        build->trigger();
        events.exec();
        if (process->processId() != pid || process->state() != QProcess::Running ||
            output->toPlainText() != previous || !editor->isModified() || fileContents(path) != original) {
            return "A failed save interrupted the active run or changed its output";
        }

        editors->setCurrentEditor(editor);
        const auto copyPath = project.filePath(QStringLiteral("latin1 copy.html"));
        if (editor->saveAs(copyPath) || QFileInfo::exists(copyPath) || editor->filePath() != path) {
            return "Saving unencodable text as a new file created or renamed it";
        }
        view->undo();
        view->moveCursor(QTextCursor::End);
        view->insertPlainText(QString::fromLatin1("\xe9\n"));
        if (!editor->save() || fileContents(path) != original + "\xe9\r\n" || editor->isModified()) {
            return "Saving representable text did not preserve Latin-1 or CRLF";
        }
        app->editorManager()->closeEditor(editor);
        return {};
    }

    static QByteArray verifyShortcutScheme(LiteApi::IApplication *app)
    {
        const QString type = QStringLiteral("option/liteapp");
        std::unique_ptr<LiteApi::IOption> option;
        for (auto *factory : app->optionManager()->factoryList()) {
            if (factory->mimeTypes().contains(type)) {
                option.reset(factory->create(type));
                break;
            }
        }
        auto *page = option ? option->widget() : nullptr;
        auto *import = page ? page->findChild<QPushButton *>(QStringLiteral("importButton")) : nullptr;
        auto *exportButton = page ? page->findChild<QPushButton *>(QStringLiteral("exportButton")) : nullptr;
        QTemporaryDir directory;
        if (!import || !exportButton || !directory.isValid()) {
            return "Could not prepare the shortcut scheme check";
        }
        option->load();
        auto *tree = page->findChild<QTreeView *>("keysTreeView");
        auto *standard = page->findChild<QCheckBox *>("standardCheckBox");
        auto *warning = page->findChild<QLabel *>("shortcutWarning");
        auto *zoom = action(app, "DocumentIncreaseFontSize");
        auto *build = action(app, "Build");
        if (!tree || !standard || !warning || !zoom || !build || !warning->text().isEmpty())
            return "Missing shortcut controls or conflicts in the default keymap";
        auto *model = tree->model();
        const auto binding = [&](const QString &id) {
            for (int i = 0; i < model->rowCount(); ++i) {
                const auto group = model->index(i, 0);
                for (int row = 0; row < model->rowCount(group); ++row)
                    if (model->index(row, 0, group).data().toString() == id)
                        return model->index(row, 2, group);
            }
            return QModelIndex();
        };
        if (binding("DocumentDecreaseFontSize").data().toString() != "Ctrl+Alt+6" ||
            binding("DecreaseFontSize").data().toString() != "Ctrl+Alt+6")
            return "Legacy shared font shortcut was not migrated";
        const auto previous = binding("Build").data();
        const auto zoomKeys = zoom->shortcuts();
        model->setData(binding("Build"), "Ctrl+T");
        standard->toggle();
        if (binding("Build").data().toString() != "Ctrl+T" || warning->text().isEmpty())
            return "Shortcut filtering discarded an edit or hid a conflict";
        model->setData(binding("Build"), QString());
        model->setData(binding("DecreaseFontSize"), "Ctrl+-");
        option->save();
        if (action(app, "DocumentDecreaseFontSize")->shortcut() != QKeySequence("Ctrl+Alt+6"))
            return "Changing editor zoom changed the document shortcut";
        if (!warning->text().isEmpty() || !build->shortcuts().isEmpty() ||
            build->toolTip() != build->text() || zoom->shortcuts() != zoomKeys)
            return "Clearing Build left a stale shortcut or changed document zoom";
        model->setData(binding("Build"), previous);
        option->save();
        const QString shortcutKey = QStringLiteral("Build/BuildAndRun");
        const QString shortcut = QStringLiteral("Ctrl+Alt+7");
        const QString oldPath = directory.filePath(QStringLiteral("legacy.kms"));
        const QString newPath = directory.filePath(QStringLiteral("exported.kms"));
        QSettings legacy(oldPath, QSettings::IniFormat);
        legacy.setValue(QStringLiteral("liteidex/version"), 1);
        legacy.setValue(shortcutKey, shortcut);
        legacy.setValue("Editor/GotoLine", "Ctrl+Alt+L");
        legacy.setValue("Document/IncreaseFontSize", "Ctrl+Alt+6");
        legacy.setValue(QStringLiteral("GolangEdit/FindUsages"), QStringLiteral("Ctrl+Shift+U"));
        legacy.setValue(QStringLiteral("Gopls/References"), QStringLiteral("Ctrl+Alt+9"));
        legacy.sync();
        if (legacy.status() != QSettings::NoError) return "Could not write the legacy shortcut fixture";

        const auto chooseFile = [](QPushButton *button, const QString &path) {
            driveModalDialog<QFileDialog>([&] { button->click(); }, [&](QFileDialog *dialog) {
                // selectFile() preserves the text of a focused filename field.
                dialog->setFocus();
                dialog->selectFile(path);
                QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection);
            });
        };
        chooseFile(import, oldPath);
        chooseFile(exportButton, newPath);

        const QSettings exported(newPath, QSettings::IniFormat);
        if (exported.value(QStringLiteral("liteide/version")).toInt() != 1 ||
            exported.contains(QStringLiteral("liteidex/version")) ||
            exported.value(shortcutKey).toString() != shortcut ||
            exported.value("Editor/GotoLine").toString() != "Ctrl+Alt+L" ||
            exported.value("Document/IncreaseFontSize").toString() != "Ctrl+Alt+6" ||
            exported.contains(QStringLiteral("Gopls/References")) ||
            exported.value(QStringLiteral("GolangEdit/FindUsages")).toString() != QStringLiteral("Ctrl+Shift+U; Ctrl+Alt+9")) {
            return "Could not round-trip a legacy shortcut scheme under the current format key";
        }
        return {};
    }

    static QByteArray verifyEditorSearch(LiteApi::IApplication *app, const QDir &project)
    {
        auto *editor = app->fileManager()->openEditor(project.filePath(QStringLiteral("matches.txt")));
        auto *textEditor = LiteApi::getTextEditor(editor);
        auto *view = LiteApi::getPlainTextEdit(editor);
        if (!textEditor || !view) return "Could not open the editor search fixture";
        const auto snapshot = [view] {
            auto *viewport = view->viewport();
            QImage image(viewport->size(), QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            viewport->render(&image);
            return image;
        };
        const auto unmarked = snapshot();
        LiteApi::FindOption option{};
        option.findText = QStringLiteral("foo.bar");
        option.matchCase = true;
        option.backWard = true;
        textEditor->setFindOption(&option);
        if (snapshot() == unmarked) return "Backward search did not paint the literal match";

        option.useRegexp = true;
        option.findText = QStringLiteral("(?=foo)|\\bcaf\\w+\\b");
        textEditor->setFindOption(&option);
        if (snapshot() == unmarked) return "Editor search did not paint matches after zero-width results";

        textEditor->setFindOption(nullptr);
        view->setPlainText(QStringLiteral("regular line\n").repeated(5000) + QStringLiteral("late marker\n"));
        auto *strip = view->childAt(view->viewport()->geometry().topRight() + QPoint(3, 4));
        if (!strip || strip == view->viewport()) return "Could not locate the editor search strip";
        option.useRegexp = false;
        option.findText = QStringLiteral("regular");
        textEditor->setFindOption(&option);
        option.findText = QStringLiteral("late marker");
        textEditor->setFindOption(&option);
        if (!waitFor([strip] {
            const auto image = strip->grab().toImage();
            for (int y = 0; y < image.height(); ++y) {
                if (image.pixelColor(image.width() / 2, y) == QColor(Qt::darkYellow))
                    return y > image.height() / 2;
            }
            return false;
        })) {
            return "Large-file search left stale marks or missed the match in the last batch";
        }
        textEditor->setFindOption(nullptr);
        view->document()->setModified(false);
        app->editorManager()->closeEditor(editor);
        return {};
    }

    static QByteArray verify(LiteApi::IApplication *app, LiteApi::IEditor *editor, bool expectGopls)
    {
        if (app->editorManager()->editorList().size() != 1) {
            return "The IDE opened an extra tab on startup";
        }
        const auto *recentMenu = app->actionManager()->loadMenu(ID_MENU_RECENT);
        if (!recentMenu) return "Open Recent menu is missing";
        QStringList recentSubmenus;
        for (const auto *entry : recentMenu->actions()) {
            if (entry->menu()) recentSubmenus.append(entry->text());
        }
        if (recentSubmenus != QStringList{QStringLiteral("Files"), QStringLiteral("Folders")}) {
            return "Open Recent must contain the file and folder history menus";
        }
        if (qEnvironmentVariableIsSet("LITEIDE_SMOKE_VERIFY_RELEASE")) {
            const auto runtimeError = verifyBundledQt(app);
            if (!runtimeError.isEmpty()) return runtimeError;
        }
        auto *quick = LiteApi::getQuickOpenManager(app);
        auto *palette = quick ? quick->findById("quickopen/command") : nullptr;
        auto *documents = quick ? quick->findById("quickopen/editor") : nullptr;
        if (!palette || !documents) return "Command palette or document switcher missing";
        auto *openFile = action(app, "QuickOpen");
        if (!openFile) return "Quick Open File is missing";
        openFile->trigger();
        quick->lineEdit()->setText("~" + QFileInfo(editor->filePath()).fileName());
        const bool foundOpenFile = waitFor([&] {
            return quick->currentFilter() == documents && quick->currentIndex().isValid();
        });
        quick->hidePopup();
        if (!foundOpenFile) return "Quick Open could not filter open documents with the ~ prefix";
        openFile->trigger();
        quick->lineEdit()->setText("@");
        const bool foundSymbols = waitFor([&] {
            return quick->currentFilter() && quick->currentFilter()->id() == "quickopen/symbol";
        });
        quick->hidePopup();
        if (!foundSymbols) return "Quick Open could not switch to symbols with the @ prefix";
        palette->updateModel();
        QStringList commands;
        auto *model = palette->model();
        for (int row = 0; row < model->rowCount(); ++row)
            commands.append(model->index(row, 0).data().toString().section('.', -1));
        for (const auto *id : {"QuickOpen", "QuickOpenEditor", "QuickOpenSymbol", "UpperCase",
                               "Gofmt", "TestBench", "ToolWindow_BuildOutput"}) {
            if (commands.count(QLatin1String(id)) != 1)
                return QByteArray("Missing or duplicated palette command: ") + id;
        }
        auto *fileMenu = app->actionManager()->loadMenu(ID_MENU_FILE);
        if (!fileMenu) return "Missing File menu";
        const auto fileActions = fileMenu->actions();
        const int closeIndex = fileActions.indexOf(action(app, "CloseFile"));
        auto *closeAll = action(app, "CloseAllFiles");
        if (closeIndex < 0 || !closeAll || fileActions.value(closeIndex + 1) != closeAll ||
            fileActions.value(closeIndex + 2) != action(app, "CloseAllFolders") ||
            !closeAll->shortcuts().isEmpty() || commands.count("CloseAllFiles") != 1)
            return "Unexpected File menu close actions, shortcuts or palette entries";
        auto *findMenu = app->actionManager()->loadMenu(ID_MENU_FIND);
        auto *viewMenu = app->actionManager()->loadMenu(ID_MENU_VIEW);
        auto *switcher = action(app, "QuickOpenEditor");
        if (!viewMenu || !switcher || viewMenu->actions().contains(switcher) ||
            !app->mainWindow()->actions().contains(switcher) ||
            (expectGopls ? !switcher->shortcuts().isEmpty() : switcher->shortcut() != QKeySequence("Ctrl+Alt+Y")))
            return "The document switcher should only have a shortcut when configured by the user";
        const auto direct = [&](QMenu *menu, const QString &id, const QString &key) {
            auto *item = action(app, id);
            return menu && item && menu->actions().count(item) == 1 && item->isVisible()
                   && item->shortcut() == QKeySequence(key);
        };
        for (const auto *id : {"OpenFolder", "SaveAllFiles", "Settings"}) {
            if (!direct(fileMenu, id, {})) return QByteArray("Expected unbound File command: ") + id;
        }
        if (!direct(fileMenu, "QuickOpen", "Ctrl+P") ||
            !direct(findMenu, "GotoLine", LiteApi::UseMacShortcuts ? "Meta+G" : "Ctrl+G") ||
            !direct(findMenu, "QuickOpenSymbol", {}) ||
            !direct(findMenu, "Implementation", {}) || !direct(findMenu, "FileSearch", "Ctrl+Shift+F") ||
            !direct(findMenu, "JumpToDeclaration", "F12") || !direct(findMenu, "FindUsages", "Shift+F12"))
            return "Missing top-level file or navigation command, or incorrect primary shortcut";
        for (const auto *id : {"FindNext", "FindPrevious"}) {
            auto *item = action(app, id);
            if (!item || findMenu->actions().contains(item) || !app->mainWindow()->actions().contains(item) ||
                item->shortcuts().isEmpty() || commands.count(id) != 1)
                return QByteArray("Missing find-bar shortcut or palette command: ") + id;
        }
        auto *info = action(app, "ViewInfo");
        if (!info || findMenu->actions().contains(info) || !editor->widget()->actions().contains(info) ||
            !info->shortcuts().isEmpty())
            return "Expression information should be available through the editor";
        auto *packageDoc = action(app, "ViewGodoc");
        auto *goView = LiteApi::getPlainTextEdit(editor);
        if (!packageDoc || !findMenu->actions().contains(packageDoc) || !goView)
            return "Missing package documentation in Find";
        const auto originalCursor = goView->textCursor();
        auto importCursor = goView->document()->find("smoke.test/library");
        if (importCursor.isNull()) return "Missing package import";
        importCursor.clearSelection();
        goView->setTextCursor(importCursor);
        if (!packageDoc->isVisible()) return "Package documentation hidden inside an import";
        goView->moveCursor(QTextCursor::Start);
        if (packageDoc->isVisible()) return "Package documentation visible outside imports";
        goView->setTextCursor(originalCursor);
        action(app, "GotoLine")->trigger();
        if (!quick->currentFilter() || quick->currentFilter()->id() != "quickopen/lines")
            return "Go to Line did not activate its Quick Open filter";
        quick->hidePopup();
        for (const auto *id : {"NewWindow", "CloseWindow", "FullScreen", "RunToLine", "RenameSymbol",
                               "ViewGodoc", "OrganizeImports", "ToolWindow_Folders", "ToolWindow_BuildOutput",
                               "ToolWindow_Terminal", "MoveLineUp", "MoveLineDown", "CopyLineUp", "CopyLineDown",
                               "CutLine", "CopyLine", "DeleteLine", "Duplicate", "JoinLines", "InsertLineBefore",
                               "InsertLineAfter", "Fold", "Unfold", "GotoPreviousBlock", "GotoNextBlock",
                               "GotoMatchBrace", "SelectBlock"}) {
            const auto *item = app->actionManager()->actionInfo(id);
            if (!item || !item->defks.isEmpty()) return QByteArray("Expected no default binding for ") + id;
        }
        for (const auto *id : {"Format", "GoImports", "Make", "ForceBuild", "Go Module Vendor",
                               "PrintDocument", "PrintPreview", "ExportPdf", "GoAddTags", "GoRemoveTags",
                               "GotoNextCharater", "GotoDocStart", "TitleCase", "SwapCase", "FileBuild",
                               "TestBuild", "TestCoverHtml", "GoFmt", "Go Module Init", "BlockComment", "AutoIndent"}) {
            if (app->actionManager()->actionInfo(QLatin1String(id)))
                return QByteArray("Retired action still registered: ") + id;
        }
        auto *editBar = LiteApi::getEditToolBar(editor);
        auto *editMenu = LiteApi::getEditMenu(editor);
        auto *context = LiteApi::getContextMenu(editor);
        auto *breakpoint = action(app, "Breakpoint");
        if (!editBar || !editMenu || !context || !breakpoint || !editBar->actions().contains(breakpoint))
            return "Go editor toolbar or breakpoint action missing";
        auto *completion = action(app, "CodeComplete", editor);
        if (!completion || completion->shortcuts() != QList<QKeySequence>{QKeySequence("Ctrl+J")})
            return "Manual code completion has an unexpected shortcut";
        for (const auto *id : {"CutLine", "CopyLine", "CopyLineUp", "CopyLineDown",
                               "InsertLineBefore", "InsertLineAfter", "CodeComplete", "JoinLines", "Fold", "Unfold"}) {
            auto *item = action(app, id, editor);
            if (!item || !editor->widget()->actions().contains(item) || commands.count(id) != 1)
                return QByteArray("Missing editor command in the palette: ") + id;
            for (auto *entry : editMenu->actions()) {
                if (entry == item || (entry->menu() && entry->menu()->actions().contains(item)))
                    return QByteArray("Unexpected secondary command in Edit: ") + id;
            }
        }
        const auto editActions = editMenu->actions();
        const int formatIndex = editActions.indexOf(action(app, "Gofmt"));
        if (formatIndex < 0 || editActions.value(formatIndex + 1) != action(app, "OrganizeImports") ||
            editActions.contains(action(app, "RenameSymbol")))
            return "Unexpected placement of Go editing commands";
        for (const auto *id : {"OrganizeImports", "RenameSymbol"}) {
            auto *item = action(app, id);
            if (!item || !context->actions().contains(item) ||
                !editor->widget()->actions().contains(item))
                return QByteArray("Unexpected placement of Go context command: ") + id;
        }
        const auto grouped = [](QMenu *menu, QAction *first, QAction *second) {
            if (!menu || !first || !second || menu->actions().contains(first) || menu->actions().contains(second))
                return false;
            for (auto *item : menu->actions()) {
                if (!item->menu()) continue;
                const auto entries = item->menu()->actions();
                if (entries.contains(first) && entries.contains(second)) return true;
            }
            return false;
        };
        if (!grouped(editMenu, action(app, "MoveLineUp", editor), action(app, "DeleteLine", editor)) ||
            !grouped(editMenu, action(app, "UpperCase", editor), action(app, "TabToSpaces", editor)) ||
            !grouped(editMenu, action(app, "FoldAll", editor), action(app, "UnfoldAll", editor)) ||
            !grouped(app->actionManager()->loadMenu(ID_MENU_DEBUG), action(app, "StartDebugExternal"),
                     action(app, "RemoveAllBreakPoints")))
            return "Missing editor or debug command group";
        bool sharedBreakpoint = false;
        for (auto *object : breakpoint->associatedObjects()) {
            auto *bar = qobject_cast<QToolBar *>(object);
            if (bar && bar->actions().contains(action(app, "Continue"))) sharedBreakpoint = true;
        }
        if (!sharedBreakpoint) return "Debug toolbar does not share the editor breakpoint action";
#ifndef Q_OS_MAC
        for (const auto *id : {"Cut", "Copy", "Paste"}) {
            auto *item = action(app, id, editor);
            if (!item || !editBar->actions().contains(item) || !editMenu->actions().contains(item) ||
                !context->actions().contains(item)) return "Unexpected clipboard action placement";
        }
#endif
        auto *buildBar = app->actionManager()->loadToolBar(ID_TOOLBAR_BUILD);
        auto *buildMenu = app->actionManager()->loadMenu(ID_MENU_BUILD);
        if (!buildBar || !buildMenu) return "Missing build controls";
        auto buildButtons = [buildBar] {
            QStringList ids;
            for (auto *item : buildBar->actions()) {
                if (item->isSeparator() || qobject_cast<QWidgetAction *>(item)) continue;
                ids.append(item->data().toString());
            }
            return ids;
        };
        const QStringList primary{"BuildAndRun", "Build", "Test"};
        if (buildButtons() != primary) return "Unexpected build toolbar commands";
        for (const auto &id : primary) {
            auto *item = action(app, id);
            if (!item || !buildMenu->actions().contains(item) || !buildBar->actions().contains(item) ||
                item->shortcuts().isEmpty() || item->icon().isNull() || commands.count(id) != 1)
                return "Build menu, toolbar and palette do not share " + id.toUtf8();
        }
        const QMap<QString, QString> buildKeys{
            {"BuildAndRun", "Ctrl+R"}, {"Build", "Ctrl+B"}, {"Test", "Ctrl+T"}, {"Stop", "Ctrl+F2"}
        };
        const auto checkBuildMenu = [&](bool source) {
            const auto top = primary + QStringList{"RunOptions", "Stop", "Clean", "TestCover",
                                                    "TestBench", "OtherOptions", "Config"};
            QMap<QString, QStringList> groups{
                {"RunOptions", {"Run", "RunTerm", "FileRun"}},
                {"OtherOptions", {"BuildAll", "TestAll", "FileTest", "Install", "GoGenerate", "GoVet",
                                  "Go Module Tidy", "Go Module Verify", "Go Module Graph"}}
            };
            if (!source) {
                groups["OtherOptions"].removeAll("FileTest");
                groups["RunOptions"].removeAll("FileRun");
            }
            const auto checkAction = [&](QAction *item) {
                const auto id = item->data().toString();
                if (item != action(app, id)) return false;
                if (id != "Stop" && id != "Config" && commands.count(id) != 1) return false;
                return buildKeys.contains(id) ? item->shortcuts() == QList<QKeySequence>{QKeySequence(buildKeys[id])}
                                              : item->shortcuts().isEmpty();
            };
            QStringList actual;
            for (auto *entry : buildMenu->actions()) {
                if (entry->isSeparator()) continue;
                if (auto *group = entry->menu()) {
                    actual.append(group->objectName());
                    QStringList children;
                    for (auto *item : group->actions()) {
                        if (!checkAction(item)) return false;
                        children.append(item->data().toString());
                    }
                    if (children != groups.value(group->objectName())) return false;
                } else {
                    if (!checkAction(entry)) return false;
                    actual.append(entry->data().toString());
                }
            }
            return actual == top;
        };
        if (!checkBuildMenu(true)) return "Unexpected Go build menu, shortcuts or palette entries";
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
        for (const auto *id : {"ToolWindow_EventLog", "ToolWindow_SearchResult", "ToolWindow_DebugOutput"}) {
            auto *item = action(app, id);
            const bool custom = !expectGopls && item == results;
            if (!item || !outputs->actions().contains(item) ||
                (custom ? item->shortcut() != QKeySequence("Ctrl+Shift+2") : !item->shortcuts().isEmpty()))
                return QByteArray("Unexpected output panel shortcut or placement: ") + id;
        }
        if (!direct(outputs, "ToolWindow_BuildOutput", {}) || !direct(outputs, "ToolWindow_Terminal", {}))
            return "Build output and terminal should be available without default shortcuts";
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
        const auto viewActions = view->actions();
        const int panels = viewActions.indexOf(folderAction);
        if (!reset || viewActions.last() != reset || panels < 3 ||
            viewActions.value(0) != action(app, "QuickOpenCommand") ||
            viewActions.indexOf(action(app, "Backward")) != 2 ||
            viewActions.indexOf(action(app, "Forward")) != 3 ||
            panels >= viewActions.indexOf(outputs->menuAction()))
            return "Unexpected command, navigation, panel or layout order in View";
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
        if (expectGopls && definition->shortcuts() != QList<QKeySequence>{QKeySequence("F12")})
            return "Go to Definition should have one default shortcut";
        if (app->settings()->value(QStringLiteral("gopls/usefeatures"), true).toBool() != expectGopls) {
            return "Unexpected language service preference";
        }
        const QDir project = QFileInfo(editor->filePath()).absoluteDir();
        const QString buildSettings = QStringLiteral("litebuild-custom/") + project.absolutePath();
        app->settings()->setValue(buildSettings + QStringLiteral("#use_custom_gopath"), true);
        // Go rejects relative GOPATH values. Subsequent formatting and builds must ignore this retired setting.
        app->settings()->setValue(buildSettings + QStringLiteral("#gopathOverride"), QStringList{QStringLiteral("retired-relative-path")});
        if (!expectGopls) {
            if (!definition->shortcuts().contains(QKeySequence(QStringLiteral("Ctrl+Alt+8"))) ||
                !definition->shortcuts().contains(QKeySequence(QStringLiteral("F12")))) {
                return "Go command did not retain both default and legacy shortcuts";
            }
            if (!QFile::exists(QStringLiteral("icon:images/filter.png"))) {
                return "The file tree cannot load its built-in icon";
            }
            const auto saveError = verifySaveActions(app, editor, project);
            if (!saveError.isEmpty()) return saveError;
            if (!verifyBuildConfiguration(app, project.absolutePath()))
                return "Build Configuration did not apply, discard or restore directory settings";
            auto *files = app->fileManager();
            const auto previousFolders = files->folderList();
            QTemporaryDir secondRoot;
            if (!secondRoot.isValid()) return "Could not create a second workspace root";
            const QStringList roots{project.absolutePath(), QDir(secondRoot.path()).canonicalPath()};
            files->setFolderList(roots);
            if (files->folderList() != roots) return "The file tree did not open both workspace roots";
            files->setFolderList(previousFolders);

            const QDir sdk(LiteApi::getGoEnvironment(app).value("GOROOT"));
            auto *standard = files->openEditor(sdk.filePath("src/fmt/print.go"));
            auto *standardText = LiteApi::getPlainTextEdit(standard);
            if (!standardText) return "Could not open a standard library file";
            const bool originallyReadOnly = standard->isReadOnly();
            const auto readOnlyKey = QStringLiteral("golangedit/gorootsourcereadonly");
            app->settings()->setValue(readOnlyKey, true);
            app->optionManager()->emitApplyOption("option/golangedit");
            if (!standard->isReadOnly() || !standardText->isReadOnly() || editor->isReadOnly() ||
                !standard->reload() || !standardText->isReadOnly())
                return "GOROOT protection was lost on reload or applied outside the SDK";
            editor->setReadOnly(true);
            app->editorManager()->setCurrentEditor(editor);
            if (!editor->isReadOnly()) return "Switching tabs cleared an independent read-only flag";
            app->settings()->remove(readOnlyKey);
            app->optionManager()->emitApplyOption("option/golangedit");
            if (!editor->isReadOnly()) return "Disabling SDK protection cleared another read-only flag";
            editor->setReadOnly(false);
            if (standard->isReadOnly() != originallyReadOnly)
                return "Disabling GOROOT protection changed file permissions";
            app->editorManager()->closeEditor(standard);

            auto *markdown = files->openEditor(project.filePath(QStringLiteral("notes.md")));
            auto *markdownText = LiteApi::getPlainTextEdit(markdown);
            if (!markdownText || markdown->mimeType() != "text/x-markdown" ||
                markdownText->lineWrapMode() != QPlainTextEdit::WidgetWidth ||
                app->actionManager()->actionContextForName("Markdown") ||
                !buildButtons().isEmpty() || !buildMenu->actions().isEmpty() || buildMenu->isEnabled()) {
                return "Markdown editing or build profile deactivation failed";
            }
            if (definition->isVisible() || action(app, "FindUsages")->isVisible() ||
                action(app, "QuickOpenSymbol")->isVisible() || info->isVisible() ||
                action(app, "Implementation")->isVisible() || packageDoc->isVisible())
                return "Go navigation remained visible in Markdown";
            markdownText->insertPlainText("# ");
            if (!markdownText->toPlainText().startsWith("# Example heading") ||
                !waitFor([&] { return !markdownText->document()->firstBlock().layout()->formats().isEmpty(); }))
                return "Markdown headings lost editing or highlighting";
            markdownText->undo();
            auto *upper = action(app, "UpperCase", markdown);
            if (!upper || !upper->isEnabled()) return "Missing case conversion action";
            markdownText->moveCursor(QTextCursor::Start);
            markdownText->insertPlainText(QStringLiteral("Straße"));
            auto selection = markdownText->textCursor();
            selection.setPosition(0, QTextCursor::KeepAnchor);
            markdownText->setTextCursor(selection);
            upper->trigger();
            if (markdownText->textCursor().selectedText() != "STRASSE" ||
                markdownText->textCursor().position() != 0)
                return "Case conversion lost the extent or direction of a Unicode selection";
            markdownText->undo();
            markdownText->undo();
            markdownText->selectAll();
            markdownText->insertPlainText("{\nvalue\n}");
            markdownText->selectAll();
            if (!QMetaObject::invokeMethod(markdownText, "autoIndent") ||
                !markdownText->toPlainText().contains(QRegularExpression(QStringLiteral("^\\{\n[ \\t]+value\n\\}$"))))
                return "Auto-indent did not indent and dedent a selected block";
            markdownText->undo();
            markdownText->undo();
            markdownText->moveCursor(QTextCursor::End);
            QKeyEvent newline(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, "\r");
            QApplication::sendEvent(markdownText, &newline);
            if (!markdownText->toPlainText().endsWith("\n\n")) return "Return did not insert a line";
            markdownText->undo();
            markdown->setReadOnly(true);
            QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(markdownText, &enter);
            auto *duplicate = action(app, "Duplicate", markdown);
            if (!markdownText->isReadOnly() || markdown->isModified() || !duplicate || duplicate->isEnabled())
                return "Read-only editing still accepts custom editing commands";
            markdown->setReadOnly(false);
            const auto lineAction = [&](const char *id, const QString &input, int from, int to, const QString &expected) {
                auto *command = action(app, id, markdown);
                if (!command || !command->isEnabled()) return false;
                markdownText->setPlainText(input);
                QTextCursor cursor(markdownText->document());
                cursor.setPosition(from);
                cursor.setPosition(to, QTextCursor::KeepAnchor);
                markdownText->setTextCursor(cursor);
                command->trigger();
                if (markdownText->toPlainText() != expected || markdown->isModified() != (input != expected)) {
                    qWarning() << id << input << from << to << "expected" << expected << "got"
                               << markdownText->toPlainText() << "modified" << markdown->isModified();
                    return false;
                }
                markdownText->undo();
                return markdownText->toPlainText() == input;
            };
            const QString lines = "aa\nbb\ncc";
            if (!lineAction("DeleteLine", lines, 3, 4, "aa\ncc") ||
                !lineAction("DeleteLine", lines, 6, 1, "cc") ||
                !lineAction("DeleteLine", lines, 8, 8, "aa\nbb") ||
                !lineAction("JoinLines", "one", 1, 1, "one") ||
                !lineAction("JoinLines", lines, 7, 7, lines) ||
                !lineAction("JoinLines", "a\n", 2, 2, "a\n") ||
                !lineAction("JoinLines", lines, 0, 8, "aa bb cc") ||
                !lineAction("JoinLines", "a \n\tb\n  c\n", 0, 10, "a b c\n") ||
                !lineAction("JoinLines", "a\n\nb", 0, 4, "a b") ||
                !lineAction("JoinLines", lines, 3, 3, "aa\nbb cc"))
                return "Deleting or joining lines broke selection boundaries or undo";
            const QString padded = "a  \nb  \nc  ";
            if (!lineAction("CleanWhitespace", padded, 5, 5, "a\nb\nc") ||
                !lineAction("CleanWhitespace", padded, 4, 6, "a  \nb\nc  "))
                return "Trimming trailing whitespace affected the wrong lines or changed the final newline";
            markdownText->setPlainText(lines);
            auto *toSpaces = action(app, "TabToSpaces", markdown);
            auto *toTabs = action(app, "SpacesToTab", markdown);
            if (!toSpaces || !toTabs || toSpaces->isEnabled() || toTabs->isEnabled())
                return "Indent conversion should require a selection";
            markdownText->selectAll();
            if (!toSpaces->isEnabled() || !toTabs->isEnabled()) return "Cannot convert selected indentation";
            markdownText->moveCursor(QTextCursor::Start);
            for (auto key : {Qt::Key_Up, Qt::Key_Down, Qt::Key_Return}) {
                auto cursor = markdownText->textCursor();
                cursor.setPosition(4);
                markdownText->setTextCursor(cursor);
                QKeyEvent event(QEvent::KeyPress, key, Qt::ControlModifier | Qt::ShiftModifier);
                QApplication::sendEvent(markdownText, &event);
                if (markdownText->toPlainText() != lines)
                    return "An unbound editing shortcut still modifies text";
            }
            QKeyEvent insert(QEvent::KeyPress, Qt::Key_Return, Qt::ControlModifier);
            QApplication::sendEvent(markdownText, &insert);
            if (markdownText->toPlainText() != lines) return "Unbound Ctrl+Enter still inserts a line";
            if (!lineAction("InsertLineBefore", lines, 1, 1, "\naa\nbb\ncc") ||
                !lineAction("MoveLineUp", lines, 0, 8, lines) ||
                !lineAction("MoveLineDown", lines, 7, 7, lines) ||
                !lineAction("MoveLineUp", lines, 8, 8, "aa\ncc\nbb") ||
                !lineAction("MoveLineDown", lines, 6, 0, "cc\naa\nbb") ||
                !lineAction("MoveLineDown", "aa\n\ncc\n", 0, 0, "\naa\ncc\n") ||
                !lineAction("MoveLineDown", "aa\nbb\n", 3, 3, "aa\nbb\n"))
                return "Line editing changed a file boundary, selected the wrong lines or broke undo";
            app->editorManager()->closeEditor(markdown);

            auto *module = files->openEditor(project.filePath(QStringLiteral("go.mod")));
            if (!module || buildButtons() != primary || !buildBar->actions().contains(action(app, "BuildAndRun")) ||
                !checkBuildMenu(false))
                return "Module profile did not reuse the shared build commands";
            const auto runAndFind = [&](const QString &id, const QString &expected) {
                action(app, id)->trigger();
                return waitFor([&] {
                    if (!buildFinished(app)) return false;
                    for (auto *view : app->mainWindow()->findChildren<QPlainTextEdit *>()) {
                        if (view->isReadOnly() && !view->document()->find(expected).isNull()) return true;
                    }
                    return false;
                });
            };
            if (!runAndFind("Go Module Graph", "smoke.test/project smoke.test/library@v0.0.0"))
                return "Module graph did not list the local dependency";
            app->editorManager()->closeEditor(module);
            app->editorManager()->setCurrentEditor(editor);
            if (!definition->isVisible() || !action(app, "FindUsages")->isVisible() ||
                !action(app, "QuickOpenSymbol")->isVisible())
                return "Go navigation was not restored on return to Go";
            if (buildButtons() != primary || !checkBuildMenu(true))
                return "Go source profile did not restore file actions exactly once";

            // The module's default binary is "myapp", while LiteIDE's target is "Build target".
            auto *main = files->openEditor(project.filePath("../Build target/main.go"));
            if (!main) return "Could not open the build target fixture";
            const QDir root = QFileInfo(main->filePath()).absoluteDir();
            const QString key = "litebuild-custom/" + root.absolutePath();
#ifdef Q_OS_WIN
            const QString suffix = ".exe";
#else
            const QString suffix;
#endif
            const auto binary = root.filePath(root.dirName() + suffix);
            const auto outputFor = [](const QString &path) {
                return QCoreApplication::translate("LiteBuild", "Build output: %1").arg(path);
            };
            const auto missing = QCoreApplication::translate(
                "LiteBuild", "Executable not found: %1\nUse Build or Build and Run first.").arg(binary);
            if (!runAndFind("Run", missing.section('\n', 0, 0)) || !runAndFind("RunTerm", missing.section('\n', 1)))
                return "Missing executable did not identify the target and suggest a build";
            if (!runAndFind("Test", "[no test files]"))
                return "Package test did not report a package without test files";
            const auto initialBuild = verifyBuildAndRun(app, root, "first");
            if (!initialBuild.isEmpty()) return initialBuild;
            QFile version(root.filePath("version.go"));
            if (!version.open(QIODevice::WriteOnly) ||
                version.write("package main\nfunc init() { println(\"updated-binary-marker\") }\n") < 0)
                return "Could not update the build fixture";
            version.close();
            auto *mod = files->openEditor(root.filePath("go.mod"));
            if (!mod || !runAndFind("Build", outputFor(binary)) || QFileInfo::exists(root.filePath("myapp" + suffix)))
                return "Plain Build from go.mod did not update the shared executable";
            app->editorManager()->closeEditor(mod);
            app->editorManager()->setCurrentEditor(main);
            if (!runAndFind("Run", "updated-binary-marker")) return "Run executed a stale binary after Build";
            if (!runAndFind("Clean", " clean [") || QFileInfo::exists(binary))
                return "Clean did not remove the directory-named executable";
            app->settings()->setValue(key + "#TargetBaseName", "custom name");
            const auto named = root.filePath("custom name" + suffix);
            if (!runAndFind("Build", outputFor(named))) return "Build ignored the configured executable name";
            if (!runAndFind("Clean", " clean [") || QFileInfo::exists(named))
                return "Clean did not remove the configured executable";
            const QString custom = "other name" + suffix;
            app->settings()->setValue(key + "#BuildArgs", QStringLiteral("-o=\"%1\"").arg(custom));
            app->settings()->setValue(key + "#TargetWorkDir", project.absolutePath());
            if (!runAndFind("Build", outputFor(root.filePath(custom))) ||
                !runAndFind("Run", "updated-binary-marker") ||
                !runAndFind("BuildAndRun", "updated-binary-marker") ||
                !QFileInfo::exists(project.filePath("run result \U0001F680.txt")))
                return "Build or Run lost a relative -o path with a separate working directory";
#ifdef Q_OS_LINUX
            const auto marker = project.filePath("run result \U0001F680.txt");
            if (!QFile::remove(marker)) return "Could not reset the terminal run fixture";
            action(app, "RunTerm")->trigger();
            if (!waitFor([&] { return fileContents(marker) == "first"; }))
                return "Run in Terminal did not use the configured executable and working directory";
#endif
            if (!runAndFind("Clean", " clean [") || QFileInfo::exists(root.filePath(custom)))
                return "Clean did not remove the file created with -o";
            const QDir nested(root.filePath("nested command"));
            const auto nestedBinary = nested.filePath(custom);
            app->settings()->setValue(key + "#BuildArgs", "-C \"nested command\"");
            if (!runAndFind("BuildAndRun", "nested-command-marker") ||
                !QFileInfo::exists(nested.filePath("custom name" + suffix)) || QFileInfo::exists(named))
                return "Build and Run did not respect -C during discovery, implicit -o or execution";
            app->settings()->setValue(key + "#BuildArgs", QStringLiteral("-C=\"nested command\" -o \"%1\"").arg(custom));
            if (!runAndFind("Build", outputFor(nestedBinary)) || !runAndFind("Run", "nested-command-marker"))
                return "Build and Run disagreed about a relative -o with -C";
            QFile replacement(nestedBinary);
            if (!replacement.open(QIODevice::WriteOnly | QIODevice::Truncate) || replacement.write("keep") != 4)
                return "Could not replace the test binary";
            replacement.close();
            if (!runAndFind("Clean", "Kept unverified build output") || fileContents(nestedBinary) != "keep")
                return "Clean removed or failed to identify a replaced output";
            app->editorManager()->closeEditor(main);
            auto *library = files->openEditor(project.filePath("../library/library.go"));
            if (!library) return "Could not open the library fixture";
            const QDir lib = QFileInfo(library->filePath()).absoluteDir();
            if (!runAndFind("Build", " build [") || QFileInfo::exists(lib.filePath(lib.dirName() + suffix)))
                return "Plain Build wrote an archive for a library";
            if (!runAndFind("BuildAll", " build -v ./... ["))
                return "Build All did not preserve Go's package selection";
            app->editorManager()->closeEditor(library);
            app->editorManager()->setCurrentEditor(editor);

            auto *example = files->openEditor(project.filePath(QStringLiteral("../Example 文件/hello world.go")));
            if (!example) return "Could not open the standalone example";
            action(app, "FileRun")->trigger();
            const QString result = project.filePath(QStringLiteral("../Example 文件/result.txt"));
            if (!waitFor([&] { return fileContents(result) == "ok" && buildFinished(app); }))
                return "Run Current File did not preserve a filename with spaces";
            app->editorManager()->closeEditor(example);
            app->editorManager()->setCurrentEditor(editor);

            bool hasProjectTemplates = false;
            driveModalDialog<QDialog>([&] {
                app->fileManager()->execFileWizard(project.absolutePath(), project.absolutePath());
            }, [&](QDialog *dialog) {
                auto *templates = dialog->findChild<QTreeView *>(QStringLiteral("templateTreeView"));
                QStringList directories;
                if (templates && templates->model()) {
                    const auto *model = templates->model();
                    for (int row = 0; row < model->rowCount(); ++row) {
                        const auto setup = model->index(row, 0).data(Qt::UserRole + 1).toString();
                        directories.append(QFileInfo(setup).dir().dirName());
                    }
                }
                hasProjectTemplates = directories.contains(QStringLiteral("gocmdex"))
                    && directories.contains(QStringLiteral("gopkgex"))
                    && !directories.contains(QStringLiteral("gocmd"))
                    && !directories.contains(QStringLiteral("gopkg"))
                    && !dialog->findChild<QTreeView *>(QStringLiteral("pathTreeView"));
                dialog->reject();
            });
            if (!hasProjectTemplates) return "New Project still exposes retired GOPATH templates or lost its Go templates";

            // The save prompt and shortcut file pickers are driven through Qt widgets.
            QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
            const auto identityError = verifyFileIdentity();
            if (!identityError.isEmpty()) return identityError;
            const QString encodingText = QString::fromUtf8(u8"这是一个用于验证文件编码的中文测试。编辑器应当读取文字，并保留原有编码和换行。\n");
            for (const auto *name : {"utf8-bom.txt", "utf16-be.txt", "gb18030.txt"}) {
                const QString path = project.filePath(QString::fromLatin1(name));
                const QByteArray original = fileContents(path);
                auto *encoded = app->fileManager()->openEditor(path);
                auto *encodedText = LiteApi::getPlainTextEdit(encoded);
                if (!encodedText || encodedText->toPlainText() != encodingText || encoded->isReadOnly()) {
                    return QByteArray("Could not decode the editable text fixture: ") + name;
                }
                encodedText->document()->setModified(true);
                if (!app->editorManager()->saveEditor(encoded) || fileContents(path) != original) {
                    return QByteArray("Saving changed the encoding or line endings: ") + name;
                }
                app->editorManager()->closeEditor(encoded);
            }
            const auto japanese = project.filePath("shift-jis.html");
            auto *sjis = files->openEditor(japanese);
            auto *sjisView = LiteApi::getPlainTextEdit(sjis);
            const auto bytes = fileContents(japanese);
            if (!sjisView || sjis->isReadOnly() || !sjisView->toPlainText().contains(QStringLiteral("日本語のテスト")))
                return "Could not decode Shift_JIS";
            sjisView->document()->setModified(true);
            if (!app->editorManager()->saveEditor(sjis) || fileContents(japanese) != bytes)
                return "Shift_JIS round trip changed the original bytes";
            app->editorManager()->closeEditor(sjis);
            auto *invalid = files->openEditor(project.filePath("truncated.txt"));
            if (!invalid || !invalid->isReadOnly() || !invalid->reload() || !invalid->isReadOnly())
                return "Truncated UTF-8 lost its read-only protection";
            app->editorManager()->closeEditor(invalid);
            {
                VTermWidgetBase terminal(app, 3, 20, QApplication::font(), nullptr);
                const auto combined = QStringLiteral("a\u0301b\u0301中");
                terminal.inputWrite(combined.toUtf8());
                if (terminal.getLineText(0, 0, 4) != combined || terminal.getLineText(0, 0, 1) != combined.left(2))
                    return "Terminal selection lost combining marks or wide characters";
            }
#ifndef Q_OS_WIN
            const auto terminalError = verifyUnixTerminal();
            if (!terminalError.isEmpty()) return terminalError;
#endif
            const auto rpcError = verifyRpc();
            if (!rpcError.isEmpty()) return rpcError;
            app->editorManager()->setCurrentEditor(editor);
            const auto debugError = verifyDebugger(app, project);
            if (!debugError.isEmpty()) return debugError;
            const auto shortcutError = verifyShortcutScheme(app);
            if (!shortcutError.isEmpty()) return shortcutError;
            const auto searchError = verifyFileSearch(app, project);
            if (!searchError.isEmpty()) return searchError;
            const auto editorSearchError = verifyEditorSearch(app, project);
            if (!editorSearchError.isEmpty()) return editorSearchError;
            app->editorManager()->setCurrentEditor(editor);
            const auto editError = verifyWorkspaceEdits(service, editor, text);
            if (!editError.isEmpty()) return editError;
            bool started = server->state() != QProcess::NotRunning;
            QObject monitor;
            connect(server, &QProcess::stateChanged, &monitor, [&](QProcess::ProcessState state) {
                started |= state != QProcess::NotRunning;
            });
            const QByteArray formatError = verifyAsyncSaveAll(app, editor, project);
            if (!formatError.isEmpty()) {
                return formatError;
            }
            auto *run = action(app, QStringLiteral("BuildAndRun"));
            auto *stop = action(app, QStringLiteral("Stop"));
            if (!run || !stop) return "Build and Stop actions missing";
            run->trigger();
            stop->trigger();
            const QByteArray error = verifyBuildAndRun(app, project, "core old dependency");
            if (started || definition->isEnabled()) {
                return "gopls started with the language service disabled";
            }
            if (!error.isEmpty()) {
                return error;
            }
            {
                QFile pause(project.filePath(QStringLiteral("pause next run")));
                if (!pause.open(QIODevice::WriteOnly)) return "Could not prepare the active build fixture";
            }
            run->trigger();
            if (!waitFor([&] {
                return QFileInfo::exists(project.filePath(QStringLiteral("run paused"))) && !buildFinished(app);
            })) {
                return "Build and Run did not start the process to be stopped";
            }
            const auto encodingSaveError = verifyLegacyEncodingSave(app, editor, project);
            if (!encodingSaveError.isEmpty()) return encodingSaveError;
            const auto restartError = verifyBuildAndRun(app, project, "core old dependency");
            if (!restartError.isEmpty()) return "Could not replace an active run: " + restartError;
            app->settings()->setValue(QStringLiteral("litebuild-config/go tool#GoTools"), QStringLiteral("removed-tool"));
            if (!app->fileManager()->openEditor(project.filePath(QStringLiteral("selected_test.go")))) {
                return "Could not open the selected Go test file";
            }
            if (!runAndFind("TestCover", "coverage:")) return "Test with Coverage did not print coverage";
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
            if (!files->openEditor(project.filePath("bench_test.go")) ||
                !runAndFind("FileTest", "No runnable tests in this file. Skipped.") ||
                fileContents(project.filePath("file-test-result")) != "selected")
                return "A benchmark-only file reported a successful test run";
            if (!runAndFind("TestBench", "BenchmarkSmoke"))
                return "Run Benchmarks did not run the benchmark";
            const auto ran = fileContents(project.filePath("file-test-result"));
            if (!ran.contains("benchmark") || ran.contains("selected") || ran.contains("other"))
                return "Run Benchmarks did not isolate benchmarks from regular tests";
            app->editorManager()->setCurrentEditor(editor);
            return verifyBuildErrorNavigation(app, project);
        }
        if (!waitFor([&] { return definition->isEnabled(); })) {
            return "gopls did not initialize";
        }
        palette->updateModel();
        QStringList goCommands;
        for (int row = 0; row < model->rowCount(); ++row) {
            goCommands.append(model->index(row, 0).data().toString().section('.', -1));
        }
        for (const auto *id : {"JumpToDeclaration", "FindUsages", "RenameSymbol", "OrganizeImports", "ViewInfo"}) {
            if (goCommands.count(QString::fromLatin1(id)) != 1) {
                return QByteArray("Missing or duplicated Go palette command: ") + id;
            }
        }
        for (const auto *alias : {"Definition", "References", "Rename"}) {
            if (goCommands.contains(QString::fromLatin1(alias))) {
                return QByteArray("Legacy Go alias still exposed in the palette: ") + alias;
            }
        }
        const auto diagnosticError = verifyDiagnosticVersions(app, editor, service);
        if (!diagnosticError.isEmpty()) return diagnosticError;
        {
            auto *search = LiteApi::getFileSearchManager(app)->findFileSearch("find/gopls-lsp");
            if (!search) return "Missing gopls search results";
            const auto disk = fileContents(editor->filePath());
            const auto previous = text->textCursor();
            text->moveCursor(QTextCursor::End);
            text->insertPlainText("\nfunc unsavedUsage() { main() }\n");
            auto cursor = text->document()->find("func main");
            if (cursor.isNull()) return "Missing main function";
            cursor.setPosition(cursor.selectionEnd() - 2);
            text->setTextCursor(cursor);
            bool finished = false;
            bool preview = false;
            QObject observer;
            connect(search, &LiteApi::IFileSearch::findResult, &observer, [&](const auto &result) {
                if (result.lineText.contains("unsavedUsage")) preview = true;
            });
            connect(search, &LiteApi::IFileSearch::findFinished, &observer, [&](bool) { finished = true; });
            action(app, "FindUsages")->trigger();
            if (!waitFor([&] { return finished; }) || !preview || fileContents(editor->filePath()) != disk ||
                !editor->isModified())
                return "Find Usages saved pending edits or did not preview the unsaved reference";
            text->undo();
            text->setTextCursor(previous);
        }
#ifdef Q_OS_WIN
        const auto expectedWorkspace = qEnvironmentVariable("LITEIDE_SMOKE_LONG_PROJECT");
        if (!expectedWorkspace.isEmpty() &&
            QDir::cleanPath(QDir::fromNativeSeparators(server->workingDirectory())) != expectedWorkspace) {
            return "gopls did not use the expanded Windows project path";
        }
#endif
        auto *quickOpen = LiteApi::getQuickOpenManager(app);
        auto *symbols = quickOpen ? quickOpen->findBySymbol(QStringLiteral("@")) : nullptr;
        if (!symbols) {
            return "Go document symbol navigation is unavailable";
        }
        symbols->activate();
        symbols->updateModel();
        if (!waitFor([&] {
            const auto *model = symbols->model();
            const auto match = model->match(model->index(0, 0), Qt::DisplayRole, QStringLiteral("main"), 1, Qt::MatchExactly);
            return !match.isEmpty() && !qvariant_cast<QIcon>(match.first().data(Qt::DecorationRole)).isNull();
        })) {
            return "Go document symbol navigation did not show main with an icon";
        }
        symbols->cancel();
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
        if (!info->isEnabled()) {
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

        const QString oldPath = project.filePath(QStringLiteral("save_as.go"));
        {
            QFile source(oldPath);
            const QByteArray initial("package main\n");
            if (!source.open(QIODevice::WriteOnly) || source.write(initial) != initial.size()) {
                return "Could not create the Save As fixture";
            }
        }
        auto *renamed = app->fileManager()->openEditor(oldPath);
        auto *renamedText = LiteApi::getPlainTextEdit(renamed);
        const QString renamedPath = project.filePath(QStringLiteral("renamed.go"));
        if (!renamedText || !renamed->saveAs(renamedPath)) {
            return "Could not save the Go source under a new name";
        }
        editors->currentEditorChanged(renamed);
        renamedText->setPlainText(QStringLiteral("package main\nfunc useFresh() { _ = freshOnly() }\nfunc freshOnly() int { return 0 }\n"));
        auto use = renamedText->document()->find(QStringLiteral("freshOnly"));
        use.setPosition(use.selectionStart() + 3);
        renamedText->setTextCursor(use);
        auto *renamedCompleter = LiteApi::findExtensionObject<LiteApi::ICompleter *>(renamed, "LiteApi.ICompleter");
        auto *renamedComplete = action(app, QStringLiteral("CodeComplete"), renamed);
        if (!renamedCompleter || !renamedComplete) {
            return "Completion action unavailable after Save As";
        }
        renamedComplete->trigger();
        if (!waitFor([&] { return completionVisible(renamedCompleter, QStringLiteral("freshOnly")); })) {
            return "gopls completion missed the unsaved symbol after Save As";
        }
        renamedCompleter->hidePopup();
        definition->trigger();
        if (!waitFor([&] { return renamedText->textCursor().blockNumber() == 2; }) || server->processId() != pid) {
            return "gopls did not navigate to the unsaved definition in the same process after Save As";
        }
        renamedText->document()->setModified(false);
        if (!editors->closeEditor(renamed)) {
            return "Could not close the renamed Go editor";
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
    Q_PLUGIN_METADATA(IID "liteide.SmokeTest")

};

#include "smoke-ide.moc"
