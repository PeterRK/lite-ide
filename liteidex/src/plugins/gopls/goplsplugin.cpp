#include "goplsplugin.h"
#include "goplsclient.h"
#include "goplssearchresults.h"
#include "liteenvapi/liteenvapi.h"
#include "golangastapi/golangastapi.h"
#include "liteeditorapi/liteeditorapi.h"
#include "fileutil/fileutil.h"
#include "gopls_global.h"
#include "goplsoptionfactory.h"

#include <QCoreApplication>
#include <QApplication>
#include <QAction>
#include <QFile>
#include <QInputDialog>
#include <QDir>
#include <QFileInfo>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QStandardItem>
#include <QPlainTextEdit>
#include <QPointer>
#include <QTextBlock>
#include <QRegExp>
#include <QScopedValueRollback>
#include <QSet>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <utility>

static QString goplsMarkdownToText(QString text)
{
    // JSON strings normally contain real newlines, but accept escaped ones too.
    text.replace("\\n", "\n");
    text.replace("\\r", "\r");

    QStringList result;
    bool inCodeBlock = false;
    const QStringList lines = text.split("\n", Qt::KeepEmptyParts);
    QRegExp linkPattern("\\[([^\\]]+)\\]\\([^\\)]*\\)");
    QRegExp bulletPattern("^\\s*[-*+]\\s+");
    QRegExp pkgDocPattern("^\\s*\\[.* on pkg\\.go\\.dev\\]\\([^\\)]*\\)\\s*$");
    foreach (QString line, lines) {
        QString trimmed = line.trimmed();
        if (trimmed.startsWith("```")) {
            inCodeBlock = !inCodeBlock;
            continue;
        }
        if (!inCodeBlock) {
            if (pkgDocPattern.exactMatch(line)) {
                continue;
            }
            if (trimmed == "---" || trimmed == "***" || trimmed == "___") {
                line.clear();
            }
            while (linkPattern.indexIn(line) >= 0) {
                line.replace(linkPattern.cap(0), linkPattern.cap(1));
            }
            line.replace("**", "");
            line.replace("__", "");
            line.replace("`", "");
            if (bulletPattern.indexIn(line) == 0) {
                line.remove(0, bulletPattern.matchedLength());
            }
            // Keep tooltip lines readable without changing code blocks.
            while (line.size() > 90) {
                int breakAt = line.lastIndexOf(' ', 90);
                if (breakAt <= 0) {
                    break;
                }
                result.append(line.left(breakAt));
                line = line.mid(breakAt + 1);
            }
        }
        result.append(line);
    }
    QString plainText = result.join("\n");
    while (plainText.contains("\n\n\n")) {
        plainText.replace("\n\n\n", "\n\n");
    }
    return plainText.trimmed();
}

GoplsPlugin::GoplsPlugin() : m_liteApp(0), m_client(0), m_completer(0), m_ready(false),
    m_restartClient(false),
    m_searchResults(0), m_definitionAction(0), m_referencesAction(0), m_implementationAction(0)
    , m_renameAction(0), m_formatAction(0), m_organizeImportsAction(0), m_appLoaded(false), m_loggedProgram(false), m_useFeatures(false), m_showDiagnostics(false)
{
}

GoplsPlugin::~GoplsPlugin()
{
    cancelWorkspaceEnvironmentQuery();
    if (m_client) {
        disconnect(m_client,0,this,0);
        m_client->stop();
    }
}

bool GoplsPlugin::load(LiteApi::IApplication *app)
{
    m_liteApp = app;
    m_useFeatures = app->settings()->value(GOPLS_USE_FEATURES, true).toBool();
    m_showDiagnostics = app->settings()->value(GOPLS_SHOW_DIAGNOSTICS,false).toBool();
    app->optionManager()->addFactory(new GoplsOptionFactory(app,this));
    m_client = new GoplsClient(this);
    m_searchResults = new GoplsSearchResults(this);
    LiteApi::IFileSearchManager *searchManager = LiteApi::getFileSearchManager(app);
    if (searchManager) {
        searchManager->addFileSearch(m_searchResults);
    }
    LiteApi::IActionContext *actions = app->actionManager()->getActionContext(this,"Gopls");
    m_definitionAction = new QAction(tr("Go to Definition (gopls)"),this);
    m_referencesAction = new QAction(tr("Find All References (gopls)"),this);
    m_implementationAction = new QAction(tr("Find All Implementations (gopls)"),this);
    m_renameAction = new QAction(tr("Rename Symbol (gopls)"),this);
    m_formatAction = new QAction(tr("Format Document (gopls)"),this);
    m_organizeImportsAction = new QAction(tr("Organize Imports (gopls)"),this);
    actions->regAction(m_definitionAction,"Definition","");
    actions->regAction(m_referencesAction,"References","");
    actions->regAction(m_implementationAction,"Implementation","");
    actions->regAction(m_renameAction,"Rename","");
    actions->regAction(m_formatAction,"Format","");
    actions->regAction(m_organizeImportsAction,"OrganizeImports","");
    m_hoverAction = new QAction(this);
    connect(m_hoverAction, &QAction::triggered, this, [this] {
        auto *editor = m_liteApp->editorManager()->currentEditor();
        if (auto *view = LiteApi::getPlainTextEdit(editor)) {
            auto cursor = view->textCursor();
            LiteApi::selectWordUnderCursor(cursor);
            requestHover(editor, cursor, view->viewport()->mapToGlobal(view->cursorRect(cursor).bottomLeft()));
        }
    });
    app->extension()->addObject("LiteApi.GoplsHoverAction",m_hoverAction);
    setServerActionsEnabled(false);
    connect(m_definitionAction,SIGNAL(triggered()),this,SLOT(goToDefinition()));
    connect(m_referencesAction,SIGNAL(triggered()),this,SLOT(findReferences()));
    connect(m_implementationAction,SIGNAL(triggered()),this,SLOT(findImplementations()));
    connect(m_renameAction,SIGNAL(triggered()),this,SLOT(renameSymbol()));
    connect(m_formatAction,SIGNAL(triggered()),this,SLOT(formatDocument()));
    connect(m_organizeImportsAction,SIGNAL(triggered()),this,SLOT(organizeImports()));
    app->extension()->addObject("LiteApi.IGoplsService",m_client);
    app->extension()->addObject("LiteApi.IGoDocumentSymbols",this);
    app->extension()->addObject("LiteApi.GoplsDefinitionAction",m_definitionAction);
    app->extension()->addObject("LiteApi.GoplsReferencesAction",m_referencesAction);
    app->extension()->addObject("LiteApi.GoplsRenameAction",m_renameAction);
    connect(app,SIGNAL(loaded()),this,SLOT(appLoaded()));
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        m_appLoaded = false;
        m_restartClient = false;
        cancelWorkspaceEnvironmentQuery();
        m_client->stop();
    });
    connect(app->optionManager(),SIGNAL(applyOption(QString)),this,SLOT(applyOption(QString)));
    connect(m_client,SIGNAL(initialized()),this,SLOT(clientInitialized()));
    connect(m_client,SIGNAL(stopped()),this,SLOT(clientStopped()));
    connect(m_client,SIGNAL(logMessage(QString,bool)),this,SLOT(clientLog(QString,bool)));
    connect(m_client,SIGNAL(response(int,QString,QJsonValue,QJsonObject)),this,SLOT(clientResponse(int,QString,QJsonValue,QJsonObject)));
    connect(m_client,SIGNAL(notification(QString,QJsonValue)),this,SLOT(clientNotification(QString,QJsonValue)));
    connect(m_client,SIGNAL(serverRequest(int,QString,QJsonValue)),this,SLOT(serverRequest(int,QString,QJsonValue)));
    connect(app->editorManager(),SIGNAL(editorCreated(LiteApi::IEditor*)),this,SLOT(editorCreated(LiteApi::IEditor*)));
    connect(app->editorManager(),SIGNAL(currentEditorChanged(LiteApi::IEditor*)),this,SLOT(currentEditorChanged(LiteApi::IEditor*)));
    connect(app->editorManager(),SIGNAL(editorAboutToClose(LiteApi::IEditor*)),this,SLOT(editorAboutToClose(LiteApi::IEditor*)));
    connect(app->editorManager(),SIGNAL(editorSaved(LiteApi::IEditor*)),this,SLOT(editorSaved(LiteApi::IEditor*)));
    connect(app->editorManager(), &LiteApi::IEditorManager::editorLinkActivated, this,
            [this](const QString &fileName, int line, int column, bool &handled) {
        if (!handled && m_ready && isGoEditor(m_liteApp->editorManager()->currentEditor())) {
            handled = true;
            navigateToDefinition(fileName, line, column);
        }
    }, Qt::DirectConnection);
    auto *environment = LiteApi::getEnvManager(app);
    connect(environment, &LiteApi::IEnvManager::currentEnvChanged, this, &GoplsPlugin::environmentChanged);
    connect(environment, &LiteApi::IEnvManager::projectEnvironmentChanged, this, [this] {
        if (m_environmentReady) {
            environmentChanged(nullptr);
        }
    });
    return true;
}


bool GoplsPlugin::eventFilter(QObject *object, QEvent *event)
{
    LiteApi::IEditor *editor = m_hoverViewports.value(object);
    if (!editor || !m_useFeatures || !m_ready) {
        return false;
    }
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton) {
            return false;
        }
        const bool modified = mouse->modifiers() == Qt::ControlModifier || mouse->modifiers() == Qt::MetaModifier;
        const QPoint pos = mouse->position().toPoint();
        if (event->type() == QEvent::MouseButtonPress) {
            m_clickViewport = modified ? object : nullptr;
            m_clickPosition = pos;
            if (modified) {
                // Resolve the clicked symbol independently of any hover preview.
                if (auto *liteEditor = LiteApi::getLiteEditor(editor)) {
                    liteEditor->clearLink();
                }
            }
        } else {
            const bool click = m_clickViewport == object && modified
                && (pos - m_clickPosition).manhattanLength() < QApplication::startDragDistance();
            m_clickViewport.clear();
            if (click && editor == m_liteApp->editorManager()->currentEditor()
                && m_liteApp->settings()->value(GOPLS_MOUSE_NAVIGATION, true).toBool()) {
                auto *view = LiteApi::getPlainTextEdit(editor);
                if (view && !view->textCursor().hasSelection()) {
                    view->setTextCursor(view->cursorForPosition(pos));
                    goToDefinition();
                }
            }
        }
        return false;
    }
    if (event->type() != QEvent::ToolTip || !m_liteApp->settings()->value(GOPLS_MOUSE_INFO, true).toBool()) {
        return false;
    }
    if (QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::MetaModifier)) {
        return true;
    }
    QPlainTextEdit *plainTextEdit = LiteApi::getPlainTextEdit(editor);
    if (!plainTextEdit) {
        return LiteApi::IPlugin::eventFilter(object,event);
    }
    QHelpEvent *helpEvent = static_cast<QHelpEvent*>(event);
    QTextCursor cursor = plainTextEdit->cursorForPosition(helpEvent->pos());
    LiteApi::selectWordUnderCursor(cursor);
    requestHover(editor,cursor,helpEvent->globalPos());
    return true;
}

QString GoplsPlugin::workspaceRoot() const
{
    LiteApi::IProject *project = m_liteApp->projectManager()->currentProject();
    if (project) {
        QStringList folders = project->folderList();
        if (!folders.isEmpty()) {
            return QFileInfo(folders.first()).absoluteFilePath();
        }
        if (!project->filePath().isEmpty()) {
            QFileInfo info(project->filePath());
            return info.isDir() ? info.absoluteFilePath() : info.absolutePath();
        }
    }
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (editor && !editor->filePath().isEmpty()) {
        return QFileInfo(editor->filePath()).absolutePath();
    }
    return QDir::currentPath();
}

QString GoplsPlugin::workspaceKey() const
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    QDir dir(workspaceRoot());
    if (editor && !editor->filePath().isEmpty()) {
        dir = QFileInfo(editor->filePath()).absoluteDir();
    }
    const QString goWork = LiteApi::getSysEnvironment(m_liteApp).value("GOWORK");
    if (QDir::isAbsolutePath(goWork) && QFileInfo(goWork).isFile()) {
        return QDir::cleanPath(goWork);
    }
    QString module;
    while (dir.exists()) {
        if (goWork != "off" && QFileInfo(dir.filePath("go.work")).isFile()) {
            return QFileInfo(dir.filePath("go.work")).absoluteFilePath();
        }
        if (module.isEmpty() && QFileInfo(dir.filePath("go.mod")).isFile()) {
            module = dir.filePath("go.mod");
        }
        if (!dir.cdUp()) {
            break;
        }
    }
    return module.isEmpty() ? workspaceRoot() : module;
}

static QStringList dependencySourceDirectories(LiteApi::IApplication *app, const QProcessEnvironment &environment)
{
    QStringList directories;
    const QString goroot = environment.value("GOROOT");
    if (!goroot.isEmpty()) {
        directories.append(QDir(goroot).filePath("src"));
    }

    const QString configuredCache = environment.value("GOMODCACHE");
    if (!configuredCache.isEmpty()) {
        directories.append(configuredCache);
    } else {
        const auto *manager = LiteApi::getEnvManager(app);
        const auto *current = manager ? manager->currentEnv() : nullptr;
        if (current) {
            directories.append(current->goEnvMap().value("GOMODCACHE"));
        }
        const auto gopath = environment.value("GOPATH").split(QDir::listSeparator(), Qt::SkipEmptyParts).value(0);
        if (!gopath.isEmpty()) {
            directories.append(QDir(gopath).filePath("pkg/mod"));
        }
    }
    directories.removeAll(QString());
    directories.removeDuplicates();
    return directories;
}

static QString canonicalPath(const QString &path)
{
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

static bool isWithin(const QDir &directory, const QString &path)
{
    const QString relative = directory.relativeFilePath(path);
    return !QDir::isAbsolutePath(relative) && relative != ".." && !relative.startsWith("../");
}

bool GoplsPlugin::isDependencySource(LiteApi::IEditor *editor) const
{
    if (!isGoEditor(editor) || m_workspaceDirectory.isEmpty()) {
        return false;
    }
    if (m_dependencyDefinitionFiles.value(editor) == editor->filePath()) {
        return true;
    }
    if (m_dependencySourceDirs.isEmpty()) {
        return false;
    }
    const QString sourcePath = canonicalPath(editor->filePath());
    const QString workspacePath = canonicalPath(m_workspaceDirectory);
    const auto sourceDirs = m_dependencySourceDirs + m_previousDependencySourceDirs;
    for (const auto &path : sourceDirs) {
        const QDir directory(canonicalPath(path));
        if (isWithin(directory, sourcePath) && !isWithin(directory, workspacePath)) {
            return true;
        }
    }
    return false;
}

void GoplsPlugin::appLoaded()
{
    m_appLoaded = true;
    currentEditorChanged(m_liteApp->editorManager()->currentEditor());
}

void GoplsPlugin::startForCurrentEditor()
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    // The first environment notification arrives when the asynchronous go env query finishes.
    if (!m_appLoaded || !m_environmentReady || !m_useFeatures || !isGoEditor(editor) || m_client->isRunning()) {
        return;
    }

    const bool browsingDependency = isDependencySource(editor) && QFileInfo(m_workspaceDirectory).isDir();
    const QString key = browsingDependency ? m_workspaceKey : workspaceKey();
    const QString directory = browsingDependency ? m_workspaceDirectory : QFileInfo(editor->filePath()).absolutePath();
    if (m_workspaceEnvironmentQuery && key == m_workspaceKey && directory == m_workspaceDirectory) {
        return;
    }
    cancelWorkspaceEnvironmentQuery();

    QProcessEnvironment environment = LiteApi::getGoEnvironment(m_liteApp);
    QString program = FileUtil::lookupGoBin("gopls",m_liteApp,environment,true);
    if (program.isEmpty()) {
        setStartFailed(true);
        clientLog("gopls was not found in the LiteIDE installation or on PATH",true);
        return;
    } else if (!m_loggedProgram) {
        clientLog(QString("Found gopls at %1").arg(program),false);
        m_loggedProgram = true;
    }
    setStartFailed(false);

    if (key != m_workspaceKey) {
        m_dependencySourceDirs.clear();
        m_dependencyDefinitionFiles.clear();
    }
    m_workspaceKey = key;
    m_workspaceDirectory = directory;
    if (!browsingDependency) {
        m_previousDependencySourceDirs.clear();
        resetStandaloneTags();
    }

    resolveWorkspaceEnvironment(directory, LiteApi::getProjectGoEnvironment(m_liteApp, directory),
                                [this, program, browsingDependency](const QProcessEnvironment &resolved) {
        startClient(program, resolved, browsingDependency);
    });
}

bool GoplsPlugin::canRetryStart() const
{
    return m_appLoaded && m_useFeatures && m_startFailed &&
           isGoEditor(m_liteApp->editorManager()->currentEditor());
}

void GoplsPlugin::retryStart()
{
    if (canRetryStart()) {
        startForCurrentEditor();
    }
}

void GoplsPlugin::setStartFailed(bool failed)
{
    if (m_startFailed != failed) {
        m_startFailed = failed;
        emit startFailureChanged();
    }
}

void GoplsPlugin::resolveWorkspaceEnvironment(const QString &directory, QProcessEnvironment environment,
                                             std::function<void(const QProcessEnvironment &)> resolved)
{
    const QString go = LiteApi::goToolchainQueryExecutable(m_liteApp, environment);
    if (go.isEmpty()) {
        resolved(environment);
        return;
    }

    auto *query = new QProcess(this);
    m_workspaceEnvironmentQuery = query;
    auto queryEnvironment = environment;
    // Let Go select the workspace SDK before setting GOROOT for gopls.
    queryEnvironment.remove("GOROOT");
    query->setProcessEnvironment(queryEnvironment);
    query->setWorkingDirectory(directory);

    auto complete = [this, query, environment = std::move(environment), resolved = std::move(resolved)](bool success) mutable {
        query->deleteLater();
        if (query != m_workspaceEnvironmentQuery) {
            return;
        }
        m_workspaceEnvironmentQuery = nullptr;
        if (success) {
            const QString goroot = QString::fromUtf8(query->readAllStandardOutput()).trimmed();
            if (!goroot.isEmpty()) {
                environment.insert("GOROOT", goroot);
            }
        }
        resolved(environment);
    };
    connect(query, &QProcess::started, this, [this, query] {
        if (query != m_workspaceEnvironmentQuery) {
            query->kill();
        }
    });
    connect(query, &QProcess::finished, this, [complete](int code, QProcess::ExitStatus status) mutable {
        complete(code == 0 && status == QProcess::NormalExit);
    });
    connect(query, &QProcess::errorOccurred, this, [complete](QProcess::ProcessError error) mutable {
        if (error == QProcess::FailedToStart) {
            complete(false);
        }
    });
    QTimer::singleShot(3000, query, &QProcess::kill);
    query->start(go, {QStringLiteral("env"), QStringLiteral("GOROOT")});
}

void GoplsPlugin::cancelWorkspaceEnvironmentQuery()
{
    if (auto *query = std::exchange(m_workspaceEnvironmentQuery, nullptr)) {
        query->kill();
    }
}

void GoplsPlugin::startClient(const QString &program, const QProcessEnvironment &environment, bool browsingDependency)
{
    auto *editor = m_liteApp->editorManager()->currentEditor();
    if (!m_appLoaded || !m_useFeatures || !isGoEditor(editor) || m_client->isRunning()) {
        return;
    }
    if (!browsingDependency) {
        applyEditorBuildTags(editor,false);
    }

    const QFileInfo workspaceFile(m_workspaceKey);
    const QString root = workspaceFile.isFile() ? workspaceFile.absolutePath() : m_workspaceKey;
    QJsonObject capabilities;
    QJsonObject textDocument;
    QJsonObject completion;
    QJsonObject completionItem;
    completionItem.insert("snippetSupport",false);
    completion.insert("completionItem",completionItem);
    textDocument.insert("completion",completion);
    textDocument.insert("documentSymbol",QJsonObject{{"hierarchicalDocumentSymbolSupport",true}});
    textDocument.insert("synchronization",QJsonObject());
    capabilities.insert("textDocument",textDocument);
    QJsonObject workspace;
    workspace.insert("applyEdit",true);
    workspace.insert("configuration",true);
    capabilities.insert("workspace",workspace);

    QJsonObject params;
    params.insert("processId",qint64(QCoreApplication::applicationPid()));
    params.insert("clientInfo",QJsonObject{{"name","LiteIDE"},{"version",m_liteApp->ideVersion()}});
    params.insert("rootUri",QUrl::fromLocalFile(root).toString());
    params.insert("capabilities",capabilities);
    params.insert("initializationOptions",goplsSettings());
    params.insert("workspaceFolders",QJsonArray{QJsonObject{{"uri",QUrl::fromLocalFile(root).toString()},{"name",QFileInfo(root).fileName()}}});
    m_environment = environment;
    const auto dependencySourceDirs = dependencySourceDirectories(m_liteApp, m_environment);
    if (browsingDependency && m_dependencySourceDirs != dependencySourceDirs) {
        // The open dependency tab can still point into the old cache after an environment change.
        m_previousDependencySourceDirs += m_dependencySourceDirs;
        m_previousDependencySourceDirs.removeDuplicates();
    }
    m_dependencySourceDirs = dependencySourceDirs;
    auto serverEnvironment = environment;
    if (!serverEnvironment.contains("GOGC") && !serverEnvironment.contains("GOMEMLIMIT")) {
        const QString bundledGopls = FileUtil::findExecute(QDir(m_liteApp->applicationPath()).filePath("gopls"));
        if (program == bundledGopls) {
            // Keep the language server's heap smaller for the core package.
            serverEnvironment.insert("GOGC", "60");
        }
    }
    if (!m_client->start(program, root, serverEnvironment, params)) {
        m_workspaceDirectory.clear();
        m_dependencySourceDirs.clear();
        m_previousDependencySourceDirs.clear();
        m_dependencyDefinitionFiles.clear();
        setStartFailed(true);
    }
}

void GoplsPlugin::clientInitialized()
{
    if (!m_useFeatures || m_restartClient) {
        return;
    }
    auto *editor = m_liteApp->editorManager()->currentEditor();
    if (isGoEditor(editor) && !isDependencySource(editor) && workspaceKey() != m_workspaceKey) {
        workspaceChanged();
        return;
    }
    m_ready = true;
    setServerActionsEnabled(true);
    m_client->setProperty("liteideGoplsActive", m_useFeatures);
    if (m_restartReason.isEmpty()) {
        m_liteApp->appendLog("Gopls","gopls initialized");
    } else {
        m_liteApp->appendLog("Gopls",QString("gopls reinitialized: %1").arg(m_restartReason));
        m_restartReason.clear();
    }
    applyEditorBuildTags(editor,true);
    openDocument(editor);
    for (auto *openEditor : m_liteApp->editorManager()->editorList()) {
        if (openEditor->isModified()) {
            openDocument(openEditor);
        }
    }
    currentEditorChanged(editor);
    emit documentSymbolsAvailabilityChanged();
}

void GoplsPlugin::clientStopped()
{
    cancelWorkspaceEnvironmentQuery();
    m_ready = false;
    setServerActionsEnabled(false);
    clearDiagnostics();
    m_client->setProperty("liteideGoplsActive", false);
    m_openDocuments.clear();
    m_documentVersions.clear();
    if (m_completer) {
        LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
        if (editor) {
            configureCompleter(editor,false);
        }
        m_completer = 0;
    }
    m_completionEditors.clear();
    m_completionPrefixes.clear();
    m_completionRoots.clear();
    m_pendingCompletions.clear();
    m_pendingHovers.clear();
    m_hintEditors.clear();
    m_hintPositions.clear();
    m_locationRequests.clear();
    m_locationSearchText.clear();
    m_pendingDefinition = 0;
    m_editRequests.clear();
    m_editRequestEditors.clear();
    m_completionAdditionalEdits.clear();
    m_navigationEditors.clear();
    m_navigationPositions.clear();
    m_navigationStarts.clear();
    m_navigationEnds.clear();
    m_clickViewport.clear();
    m_metadataWarnings.clear();
    if (!m_restartClient && m_appLoaded) {
        const bool goEditor = isGoEditor(m_liteApp->editorManager()->currentEditor());
        setStartFailed(m_useFeatures && goEditor);
    }
    emit documentSymbolsAvailabilityChanged();
    if (m_restartClient) {
        m_restartClient = false;
        // The process can emit stopped() from inside stop().
        QMetaObject::invokeMethod(this, &GoplsPlugin::startForCurrentEditor, Qt::QueuedConnection);
    } else {
        m_workspaceDirectory.clear();
        m_dependencySourceDirs.clear();
        m_previousDependencySourceDirs.clear();
        m_dependencyDefinitionFiles.clear();
    }
}

void GoplsPlugin::applyOption(const QString &option)
{
    if (option != OPTION_GOPLS) return;
    const bool showDiagnostics = m_liteApp->settings()->value(GOPLS_SHOW_DIAGNOSTICS,false).toBool();
    const bool diagnosticsChanged = showDiagnostics != m_showDiagnostics;
    if (diagnosticsChanged) {
        m_showDiagnostics = showDiagnostics;
        if (!showDiagnostics) {
            clearDiagnostics();
        }
    }
    const bool enabled = m_liteApp->settings()->value(GOPLS_USE_FEATURES, true).toBool();
    if (enabled == m_useFeatures) {
        if (diagnosticsChanged && m_ready) {
            sendGoplsSettings();
        }
        return;
    }
    m_useFeatures = enabled;
    if (!enabled) {
        setStartFailed(false);
        m_restartClient = false;
        m_restartReason.clear();
        cancelWorkspaceEnvironmentQuery();
        m_client->stop();
    }
    currentEditorChanged(m_liteApp->editorManager()->currentEditor());
}

void GoplsPlugin::clientLog(const QString &message, bool error)
{
    const QString prefix = "no package metadata for file ";
    QStringList lines = message.split('\n',Qt::SkipEmptyParts);
    bool suppress = !lines.isEmpty();
    foreach (QString line, lines) {
        line = line.trimmed();
        int index = line.indexOf(prefix);
        if (index >= 0) {
            if (m_metadataWarnings.contains(line)) {
                continue;
            }
            m_metadataWarnings.insert(line);
            handleMissingPackageMetadata(line.mid(index+prefix.length()).trimmed());
            suppress = false;
        } else {
            suppress = false;
        }
    }
    if (suppress) {
        return;
    }
    m_liteApp->appendLog("Gopls",message,error);
}

void GoplsPlugin::setServerActionsEnabled(bool enabled)
{
    for (QAction *action : {m_hoverAction, m_definitionAction, m_referencesAction, m_implementationAction,
                            m_renameAction, m_formatAction, m_organizeImportsAction}) {
        action->setEnabled(enabled);
    }
}

void GoplsPlugin::clearDiagnostics()
{
    if (m_documentVersions.isEmpty()) {
        return;
    }
    for (LiteApi::IEditor *editor : m_liteApp->editorManager()->editorList()) {
        if (auto *liteEditor = LiteApi::getLiteEditor(editor)) {
            liteEditor->clearAllNavigateMark(LiteApi::EditorNavigateBad, "gopls");
        }
    }
}

bool GoplsPlugin::isGoEditor(LiteApi::IEditor *editor) const
{
    return editor && editor->mimeType() == "text/x-gosrc" && !editor->filePath().isEmpty();
}

QString GoplsPlugin::documentUri(LiteApi::IEditor *editor) const
{
    return QUrl::fromLocalFile(QFileInfo(editor->filePath()).absoluteFilePath()).toString();
}

QJsonObject GoplsPlugin::goplsSettings() const
{
    QJsonArray tags;
    foreach (QString tag, m_standaloneTags) {
        tags.append(tag);
    }
    QJsonArray flags;
    if (!m_buildTags.isEmpty()) {
        flags.append(QString("-tags=%1").arg(m_buildTags.join(",")));
    }
    const QString diagnosticsTrigger = m_showDiagnostics ? QStringLiteral("Edit") : QStringLiteral("Save");
    return QJsonObject{{"standaloneTags",tags}, {"buildFlags",flags}, {"diagnosticsTrigger",diagnosticsTrigger}};
}

void GoplsPlugin::resetStandaloneTags()
{
    m_standaloneTags.clear();
    m_standaloneTags.append("ignore");
    m_buildTags.clear();
}

bool GoplsPlugin::setBuildTags(const QStringList &tags)
{
    QStringList filtered;
    foreach (QString tag, tags) {
        if (tag.isEmpty() || filtered.contains(tag)) {
            continue;
        }
        filtered.append(tag);
    }
    if (filtered == m_buildTags) {
        return false;
    }
    m_buildTags = filtered;
    if (m_liteApp) {
        if (m_buildTags.isEmpty()) {
            m_liteApp->appendLog("Gopls","buildFlags: (cleared)",false);
        } else {
            m_liteApp->appendLog("Gopls",QString("buildFlags: -tags=%1").arg(m_buildTags.join(",")),false);
        }
    }
    return true;
}

bool GoplsPlugin::applyEditorBuildTags(LiteApi::IEditor *editor, bool send)
{
    if (!isGoEditor(editor) || isDependencySource(editor)) {
        return false;
    }
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!textEditor) {
        return false;
    }
    if (!setBuildTags(parseCustomBuildTags(QString::fromUtf8(textEditor->utf8Data())))) {
        return false;
    }
    if (send) {
        sendGoplsSettings();
    }
    return true;
}

void GoplsPlugin::sendGoplsSettings()
{
    if (!m_client || !m_client->isRunning()) {
        return;
    }
    m_client->notify("workspace/didChangeConfiguration",
                     QJsonObject{{"settings",QJsonObject{{"gopls",goplsSettings()}}}});
}

QStringList GoplsPlugin::parseCustomBuildTags(const QString &source) const
{
    static QSet<QString> knownConstraints;
    if (knownConstraints.isEmpty()) {
        foreach (QString name, QStringList()
                 << "linux" << "darwin" << "windows" << "freebsd" << "netbsd" << "openbsd"
                 << "dragonfly" << "solaris" << "illumos" << "android" << "ios" << "js"
                 << "wasip1" << "plan9" << "aix" << "hurd" << "zos" << "nacl"
                 << "386" << "amd64" << "amd64p32" << "arm" << "arm64" << "arm64be" << "armbe"
                 << "loong64" << "mips" << "mips64" << "mips64le" << "mips64p32" << "mips64p32le"
                 << "mipsle" << "ppc" << "ppc64" << "ppc64le" << "riscv" << "riscv64"
                 << "s390" << "s390x" << "sparc" << "sparc64" << "wasm"
                 << "cgo" << "unix" << "race" << "msan" << "asan" << "boringcrypto"
                 << "gc" << "gccgo" << "purego") {
            knownConstraints.insert(name);
        }
    }

    QStringList tags;
    QRegExp ident("[A-Za-z_][A-Za-z0-9_.]*");
    foreach (QString line, source.split('\n')) {
        line = line.trimmed();
        if (line.startsWith("package ")) {
            break;
        }
        QString expr;
        if (line.startsWith("//go:build")) {
            expr = line.mid(10).trimmed();
        } else if (line.startsWith("// +build")) {
            expr = line.mid(9).trimmed();
        } else if (line.startsWith("//+build")) {
            expr = line.mid(8).trimmed();
        } else {
            continue;
        }
        int pos = 0;
        while ((pos = ident.indexIn(expr, pos)) >= 0) {
            QString tag = ident.cap(0);
            int start = pos;
            pos += ident.matchedLength();
            if (start > 0 && expr.at(start-1) == QLatin1Char('!')) {
                continue;
            }
            if (tag == "true" || tag == "false" || tag.startsWith("go1") ||
                    tag.startsWith("goexperiment") || knownConstraints.contains(tag) ||
                    tags.contains(tag)) {
                continue;
            }
            tags.append(tag);
        }
    }
    return tags;
}

void GoplsPlugin::handleMissingPackageMetadata(const QString &uri)
{
    QString fileName = QUrl(uri).toLocalFile();
    if (fileName.isEmpty()) {
        return;
    }
    LiteApi::IEditor *editor = m_liteApp->editorManager()->findEditor(fileName,true);
    if (!editor || editor != m_liteApp->editorManager()->currentEditor() || isDependencySource(editor)) {
        return;
    }
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!textEditor) {
        return;
    }
    QStringList tags = parseCustomBuildTags(QString::fromUtf8(textEditor->utf8Data()));
    bool changed = setBuildTags(tags);
    if (changed) {
        sendGoplsSettings();
    } else if (m_buildTags.isEmpty()) {
        return;
    }
    reloadDocument(editor);
}

void GoplsPlugin::editorCreated(LiteApi::IEditor *editor)
{
    connect(editor, &LiteApi::IEditor::reloaded, this, [this, editor] {
        if (!m_openDocuments.contains(editor)) {
            editorSaved(editor);
        }
    });
    if (!isGoEditor(editor)) {
        return;
    }
    connect(editor, &LiteApi::IEditor::contentsChanged, this, [this, editor] {
        editorContentsChanged(editor);
    });
    // Wait for the edit to settle so a reload cannot create an unsaved overlay.
    connect(editor, &LiteApi::IEditor::modificationChanged, this,
            [this, editor = QPointer<LiteApi::IEditor>(editor)](bool modified) {
        if (!m_ready || !modified || !editor || !editor->isModified() || m_openDocuments.contains(editor)) {
            return;
        }
        if (m_liteApp->editorManager()->editorList().contains(editor)) {
            openDocument(editor);
        }
    }, Qt::QueuedConnection);
    LiteApi::ILiteEditor *liteEditor = LiteApi::getLiteEditor(editor);
    if (liteEditor) {
        connect(liteEditor,SIGNAL(updateLink(QTextCursor,QPoint,bool)),this,SLOT(hoverRequested(QTextCursor,QPoint,bool)),Qt::UniqueConnection);
    }
    QPlainTextEdit *plainTextEdit = LiteApi::getPlainTextEdit(editor);
    if (plainTextEdit && !m_hoverViewports.contains(plainTextEdit->viewport())) {
        plainTextEdit->viewport()->installEventFilter(this);
        m_hoverViewports.insert(plainTextEdit->viewport(),editor);
    }
    addEditorActions(editor);
}

void GoplsPlugin::currentEditorChanged(LiteApi::IEditor *editor)
{
    cancelPendingDefinition();
    if (m_completer) {
        disconnect(m_completer,0,this,0);
        m_completer->setSearchSeparator(true);
        m_completer->setExternalMode(false);
        m_completer = 0;
    }
    if (!m_appLoaded || !m_useFeatures || !isGoEditor(editor)) {
        if (!m_client->isRunning()) {
            cancelWorkspaceEnvironmentQuery();
        }
        return;
    }
    if (!m_client->isRunning()) {
        startForCurrentEditor();
        return;
    }
    if (!isDependencySource(editor) && workspaceKey() != m_workspaceKey) {
        if (!FileUtil::compareFile(editor->filePath(), m_definitionNavigationFile)) {
            workspaceChanged();
            return;
        }
        // An explicitly followed definition can live in a locally replaced module.
        m_dependencyDefinitionFiles.insert(editor, editor->filePath());
    }
    if (!m_ready) {
        return;
    }
    if (applyEditorBuildTags(editor,true)) {
        reloadDocument(editor);
    }
    openDocument(editor);
    m_completer = LiteApi::findExtensionObject<LiteApi::ICompleter*>(editor,"LiteApi.ICompleter");
    configureCompleter(editor,m_useFeatures && m_completer != 0);
}

void GoplsPlugin::openDocument(LiteApi::IEditor *editor)
{
    if (!isGoEditor(editor) || m_openDocuments.contains(editor)) {
        return;
    }
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!textEditor) {
        return;
    }
    QString text = QString::fromUtf8(textEditor->utf8Data());
    int version = 1;
    m_documentVersions.insert(editor,version);
    QJsonObject textDocument;
    textDocument.insert("uri",documentUri(editor));
    textDocument.insert("languageId","go");
    textDocument.insert("version",version);
    textDocument.insert("text",text);
    m_client->notify("textDocument/didOpen",QJsonObject{{"textDocument",textDocument}});
    m_openDocuments.insert(editor);
}

void GoplsPlugin::reloadDocument(LiteApi::IEditor *editor)
{
    if (!editor || !m_client || !m_client->isRunning() || !m_openDocuments.contains(editor)) {
        return;
    }
    m_client->notify("textDocument/didClose",QJsonObject{{"textDocument",QJsonObject{{"uri",documentUri(editor)}}}});
    m_openDocuments.remove(editor);
    openDocument(editor);
}

void GoplsPlugin::changeDocument(LiteApi::IEditor *editor)
{
    if (!m_openDocuments.contains(editor)) {
        openDocument(editor);
        return;
    }
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!textEditor) {
        return;
    }
    int version = m_documentVersions.value(editor)+1;
    m_documentVersions.insert(editor,version);
    QJsonObject identifier;
    identifier.insert("uri",documentUri(editor));
    identifier.insert("version",version);
    QJsonArray changes;
    changes.append(QJsonObject{{"text",QString::fromUtf8(textEditor->utf8Data())}});
    m_client->notify("textDocument/didChange",QJsonObject{{"textDocument",identifier},{"contentChanges",changes}});
}

void GoplsPlugin::editorContentsChanged(LiteApi::IEditor *editor)
{
    if (!m_ready || !isGoEditor(editor)) {
        return;
    }
    const bool active = editor == m_liteApp->editorManager()->currentEditor();
    if (!active && !m_openDocuments.contains(editor)) {
        return;
    }
    changeDocument(editor);
    auto *textEditor = active ? LiteApi::getTextEditor(editor) : nullptr;
    if (textEditor) {
        const int pos = textEditor->textCursor().position();
        const QString previous = pos > 0 ? textEditor->textAt(pos-1,1) : QString();
        if (previous == "(" || previous == ",") {
            requestSignatureHelp(editor);
        }
    }
}

void GoplsPlugin::editorSaved(LiteApi::IEditor *editor)
{
    if (!m_ready || !editor || editor->filePath().isEmpty()) {
        return;
    }
    const bool goSource = isGoEditor(editor);
    if (!goSource) {
        const QFileInfo info(editor->filePath());
        const QString name = info.fileName();
        if (info.absoluteFilePath() == m_workspaceKey &&
            (name == "go.work" || QDir::isAbsolutePath(m_environment.value("GOWORK")))) {
            // gopls can keep the previous replacements when only the workfile's replace directives change.
            m_dependencyDefinitionFiles.clear();
            workspaceChanged();
            return;
        }
        if (name != "go.mod" && name != "go.sum" && name != "go.work" && name != "go.work.sum") {
            return;
        }
        if (name == "go.mod" || name == "go.work") {
            m_dependencyDefinitionFiles.clear();
        }
    }
    if (!goSource || !m_openDocuments.contains(editor)) {
        // LSP FileChangeType.Changed describes a disk update without a document overlay.
        const QJsonObject change{{"uri", documentUri(editor)}, {"type", 2}};
        m_client->notify("workspace/didChangeWatchedFiles", QJsonObject{{"changes", QJsonArray{change}}});
        return;
    }
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    QJsonObject params;
    params.insert("textDocument",QJsonObject{{"uri",documentUri(editor)}});
    if (textEditor) {
        params.insert("text",QString::fromUtf8(textEditor->utf8Data()));
    }
    m_client->notify("textDocument/didSave",params);
}

void GoplsPlugin::editorAboutToClose(LiteApi::IEditor *editor)
{
    m_dependencyDefinitionFiles.remove(editor);
    if (m_openDocuments.remove(editor)) {
        m_client->notify("textDocument/didClose",QJsonObject{{"textDocument",QJsonObject{{"uri",documentUri(editor)}}}});
    }
    m_documentVersions.remove(editor);
    if (editor == m_liteApp->editorManager()->currentEditor()) {
        cancelPendingDefinition();
        m_completer = 0;
    }
    int requestId = m_pendingCompletions.take(editor);
    m_completionEditors.remove(requestId);
    m_completionPrefixes.remove(requestId);
    m_completionRoots.remove(requestId);
    int hoverId = m_pendingHovers.take(editor);
    if (hoverId) {
        m_client->notify("$/cancelRequest",QJsonObject{{"id",hoverId}});
        m_hintEditors.remove(hoverId);
        m_hintPositions.remove(hoverId);
    }
    QObject *viewport = m_hoverViewports.key(editor,0);
    if (viewport) {
        viewport->removeEventFilter(this);
        m_hoverViewports.remove(viewport);
    }
    disconnect(editor,0,this,0);

    if (isGoEditor(editor) && (m_client->isRunning() || m_workspaceEnvironmentQuery)) {
        // The editor manager removes the tab after emitting editorAboutToClose.
        QMetaObject::invokeMethod(this, [this] {
            if (!m_appLoaded) {
                return;
            }
            const auto editors = m_liteApp->editorManager()->editorList();
            if (std::any_of(editors.cbegin(), editors.cend(), [this](auto *openEditor) {
                return isGoEditor(openEditor);
            })) {
                return;
            }
            m_restartClient = false;
            m_restartReason.clear();
            cancelWorkspaceEnvironmentQuery();
            m_client->stop();
        }, Qt::QueuedConnection);
    }
}

void GoplsPlugin::configureCompleter(LiteApi::IEditor *editor, bool enabled)
{
    LiteApi::ICompleter *completer = LiteApi::findExtensionObject<LiteApi::ICompleter*>(editor,"LiteApi.ICompleter");
    if (!completer) {
        return;
    }
    disconnect(completer,SIGNAL(prefixChanged(QTextCursor,QString,bool)),this,SLOT(completionRequested(QTextCursor,QString,bool)));
    disconnect(completer,SIGNAL(wordCompleted(QString,QString,QString)),this,SLOT(completionAccepted(QString,QString,QString)));
    if (enabled) {
        completer->setSearchSeparator(false);
        completer->setExternalMode(true);
        connect(completer,SIGNAL(prefixChanged(QTextCursor,QString,bool)),this,SLOT(completionRequested(QTextCursor,QString,bool)),Qt::UniqueConnection);
        connect(completer,SIGNAL(wordCompleted(QString,QString,QString)),this,SLOT(completionAccepted(QString,QString,QString)),Qt::UniqueConnection);
    } else {
        completer->setSearchSeparator(true);
        completer->setExternalMode(false);
    }
}

void GoplsPlugin::completionRequested(QTextCursor cursor, QString prefix, bool force)
{
    Q_UNUSED(cursor);
    if (!m_useFeatures || !m_ready) {
        return;
    }
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (!editor || !m_openDocuments.contains(editor) || m_completer->completionContext() != LiteApi::CompleterCodeContext) {
        return;
    }
    if (!force && !prefix.endsWith('.') && prefix.length() != m_completer->prefixMin()) {
        return;
    }

    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!textEditor) {
        return;
    }
    changeDocument(editor);
    cursor = textEditor->textCursor();

    int oldId = m_pendingCompletions.value(editor,0);
    if (oldId) {
        m_client->notify("$/cancelRequest",QJsonObject{{"id",oldId}});
        m_completionEditors.remove(oldId);
        m_completionPrefixes.remove(oldId);
        m_completionRoots.remove(oldId);
    }

    QString root;
    int dot = prefix.lastIndexOf('.');
    if (dot >= 0) {
        root = prefix.left(dot+1);
    }
    QJsonObject position{{"line",cursor.blockNumber()},{"character",cursor.positionInBlock()}};
    QJsonObject params{{"textDocument",QJsonObject{{"uri",documentUri(editor)}}},
                       {"position",position},
                       {"context",QJsonObject{{"triggerKind",prefix.endsWith('.') ? 2 : 1},
                                               {"triggerCharacter",prefix.endsWith('.') ? "." : ""}}}};
    int id = m_client->request("textDocument/completion",params);
    m_pendingCompletions.insert(editor,id);
    m_completionEditors.insert(id,editor);
    m_completionPrefixes.insert(id,prefix);
    m_completionRoots.insert(id,root);
}

QString GoplsPlugin::completionKind(int kind) const
{
    switch (kind) {
    case 2: case 3: case 4: return "func";
    case 5: return "field";
    case 6: return "var";
    case 7: case 22: return "struct";
    case 8: return "interface";
    case 9: return "package";
    case 12: return "value";
    case 13: return "type";
    case 14: return "keyword";
    case 20: case 21: return "const";
    case 25: return "type";
    default: return QString();
    }
}

bool GoplsPlugin::documentSymbolsAvailable() const
{
    return m_ready && m_useFeatures;
}

int GoplsPlugin::requestDocumentSymbols(LiteApi::IEditor *editor)
{
    if (!documentSymbolsAvailable() || !m_openDocuments.contains(editor)) {
        return 0;
    }
    changeDocument(editor);
    return m_client->request("textDocument/documentSymbol",
                             QJsonObject{{"textDocument",QJsonObject{{"uri",documentUri(editor)}}}});
}

void GoplsPlugin::clientResponse(int id, const QString &method, const QJsonValue &result, const QJsonObject &error)
{
    if (method == "textDocument/documentSymbol") {
        emit documentSymbolsReady(id, result.toArray(), error.isEmpty());
        return;
    }
    if (method == "textDocument/rename" || method == "textDocument/formatting" || method == "textDocument/codeAction") {
        handleEditResponse(id,method,result,error);
        return;
    }
    if (method == "textDocument/definition" || method == "textDocument/references" || method == "textDocument/implementation") {
        handleLocationResponse(id,result,error);
        return;
    }
    if (method == "textDocument/hover" || method == "textDocument/signatureHelp") {
        handleHintResponse(id,method,result,error);
        return;
    }
    if (method == "textDocument/completion") {
        handleCompletionResponse(id,result,error);
    }
}

void GoplsPlugin::handleEditResponse(int id, const QString &method, const QJsonValue &result, const QJsonObject &error)
{
    QString operation = m_editRequests.take(id);
    LiteApi::IEditor *editor = m_editRequestEditors.take(id);
    if (!error.isEmpty()) {
        clientLog(error.value("message").toString(),true);
        return;
    }
    if (method == "textDocument/rename") {
        applyWorkspaceEdit(result.toObject());
    } else if (method == "textDocument/formatting") {
        if (editor) applyTextEdits(documentUri(editor),result.toArray());
    } else {
        QJsonArray actions = result.toArray();
        foreach (QJsonValue value, actions) {
            QJsonObject action = value.toObject();
            if (action.contains("edit")) {
                applyWorkspaceEdit(action.value("edit").toObject());
                break;
            }
            QJsonObject command = action.value("command").toObject();
            if (command.isEmpty() && action.contains("command") && action.value("command").isString()) {
                command = action;
            }
            if (!command.isEmpty()) {
                m_client->request("workspace/executeCommand",QJsonObject{{"command",command.value("command")},
                                                                         {"arguments",command.value("arguments")}});
                break;
            }
        }
    }
    Q_UNUSED(operation);
}

void GoplsPlugin::handleLocationResponse(int id, const QJsonValue &result, const QJsonObject &error)
{
    QString requestMethod = m_locationRequests.take(id);
    if (requestMethod.isEmpty()) {
        return;
    }
    if (id == m_pendingDefinition) {
        m_pendingDefinition = 0;
    }
    QString searchText = m_locationSearchText.take(id);
    const bool isEditorLink = m_navigationEditors.contains(id);
    const auto navigationEditor = m_navigationEditors.take(id);
    QPoint navigationPosition = m_navigationPositions.take(id);
    int navigationStart = m_navigationStarts.take(id);
    int navigationEnd = m_navigationEnds.take(id);
    if (isEditorLink && (!navigationEditor || navigationEditor != m_liteApp->editorManager()->currentEditor())) {
        return;
    }
    QJsonArray locations = result.isArray() ? result.toArray() : QJsonArray{result};
    if (!error.isEmpty()) {
        clientLog(error.value("message").toString(),true);
        return;
    }
    if (requestMethod == "textDocument/definition") {
        if (!locations.isEmpty()) {
            QJsonObject location = locations.first().toObject();
            QString uri = location.value("uri").toString();
            QJsonObject range = location.value("range").toObject();
            if (uri.isEmpty()) {
                uri = location.value("targetUri").toString();
                range = location.value("targetSelectionRange").toObject();
            }
            QJsonObject start = range.value("start").toObject();
            if (navigationEditor) {
                auto *liteEditor = LiteApi::getLiteEditor(navigationEditor);
                if (!liteEditor) {
                    return;
                }
                if (uri.isEmpty() || !m_liteApp->settings()->value(GOPLS_MOUSE_NAVIGATION, true).toBool()) {
                    liteEditor->clearLink();
                    return;
                }
                LiteApi::Link link;
                link.linkTextStart = navigationStart;
                link.linkTextEnd = navigationEnd;
                link.cursorPos = navigationPosition;
                link.showNav = true;
                link.targetFileName = QUrl(uri).toLocalFile();
                link.targetLine = start.value("line").toInt();
                link.targetColumn = start.value("character").toInt();
                liteEditor->showLink(link);
                if (m_liteApp->settings()->value(GOPLS_MOUSE_INFO, true).toBool()) {
                    auto *view = LiteApi::getPlainTextEdit(navigationEditor);
                    if (view && navigationEnd < view->document()->characterCount()) {
                        QTextCursor cursor(view->document());
                        cursor.setPosition(navigationStart);
                        cursor.setPosition(navigationEnd, QTextCursor::KeepAnchor);
                        const QString location = QString("> %1:%2:%3")
                            .arg(link.targetFileName).arg(link.targetLine + 1).arg(link.targetColumn + 1);
                        requestHover(navigationEditor, cursor, view->viewport()->mapToGlobal(navigationPosition), location);
                    }
                }
                return;
            }
            if (!uri.isEmpty()) {
                navigateToDefinition(QUrl(uri).toLocalFile(), start.value("line").toInt(), start.value("character").toInt());
            }
        }
        else if (navigationEditor) {
            LiteApi::ILiteEditor *liteEditor = LiteApi::getLiteEditor(navigationEditor);
            if (liteEditor) {
                liteEditor->clearLink();
            }
        }
    } else {
        LiteApi::IFileSearchManager *manager = LiteApi::getFileSearchManager(m_liteApp);
        if (manager) {
            bool references = requestMethod == "textDocument/references";
            m_searchResults->setReplaceMode(false,!references);
            manager->setCurrentSearch(m_searchResults);
            m_searchResults->showLocations(references ? tr("All References") : tr("Implementations"),
                                           searchText,locations,false,!references);
        }
    }
}

void GoplsPlugin::navigateToDefinition(const QString &fileName, int line, int column)
{
    const QScopedValueRollback<QString> navigationFile(m_definitionNavigationFile, fileName);
    LiteApi::gotoLine(m_liteApp, fileName, line, column, true, true);
}

void GoplsPlugin::handleHintResponse(int id, const QString &method, const QJsonValue &result, const QJsonObject &error)
{
    LiteApi::IEditor *editor = m_hintEditors.take(id);
    const auto hint = m_hintPositions.take(id);
    if (method == "textDocument/hover") {
        if (!editor || m_pendingHovers.value(editor) != id) {
            return;
        }
        m_pendingHovers.remove(editor);
    }
    if (!hint.location.isEmpty() && (editor != m_liteApp->editorManager()->currentEditor()
        || !m_liteApp->settings()->value(GOPLS_MOUSE_INFO, true).toBool()
        || !m_liteApp->settings()->value(GOPLS_MOUSE_NAVIGATION, true).toBool())) {
        return;
    }
    if (!editor || !error.isEmpty() || result.isNull()) {
        if (editor && method == "textDocument/hover") {
            LiteApi::ILiteEditor *liteEditor = LiteApi::getLiteEditor(editor);
            if (liteEditor) {
                liteEditor->showToolTipInfo(hint.position,hint.location);
            }
        }
        return;
    }
    QString text;
    if (method == "textDocument/hover") {
        text = markupText(result.toObject().value("contents"));
        if (!hint.location.isEmpty()) {
            text = text.isEmpty() ? hint.location : text + "\n\n" + hint.location;
        }
    } else {
        QJsonArray signatures = result.toObject().value("signatures").toArray();
        if (!signatures.isEmpty()) {
            QJsonObject signature = signatures.first().toObject();
            text = signature.value("label").toString();
            QString documentation = markupText(signature.value("documentation"));
            if (!documentation.isEmpty()) {
                text += "\n"+documentation;
            }
        }
    }
    LiteApi::ILiteEditor *liteEditor = LiteApi::getLiteEditor(editor);
    if (liteEditor) {
        liteEditor->showToolTipInfo(hint.position,text,!hint.location.isEmpty());
    }
}

void GoplsPlugin::handleCompletionResponse(int id, const QJsonValue &result, const QJsonObject &error)
{
    LiteApi::IEditor *editor = m_completionEditors.take(id);
    QString prefix = m_completionPrefixes.take(id);
    QString rootName = m_completionRoots.take(id);
    if (!editor || m_pendingCompletions.value(editor) != id) {
        return;
    }
    m_pendingCompletions.remove(editor);
    if (!error.isEmpty() || m_liteApp->editorManager()->currentEditor() != editor) {
        return;
    }
    LiteApi::ICompleter *completer = LiteApi::findExtensionObject<LiteApi::ICompleter*>(editor,"LiteApi.ICompleter");
    if (!completer || completer->completionPrefix() != prefix) {
        return;
    }
    QJsonArray items = result.isArray() ? result.toArray() : result.toObject().value("items").toArray();
    QStandardItem *root = completer->findRoot(rootName);
    completer->clearChildItem(root);
    m_completionAdditionalEdits[completer].clear();
    LiteApi::IGolangAst *ast = LiteApi::findExtensionObject<LiteApi::IGolangAst*>(m_liteApp,"LiteApi.IGolangAst");
    int count = 0;
    foreach (QJsonValue value, items) {
        QJsonObject item = value.toObject();
        QString label = item.value("label").toString();
        QString kind = completionKind(item.value("kind").toInt());
        QString detail = item.value("detail").toString();
        if (label.isEmpty()) {
            continue;
        }
        QIcon icon;
        if (ast) {
            LiteApi::ASTTAG_ENUM tag = LiteApi::TagNone;
            if (kind == "func") tag = LiteApi::TagFunc;
            else if (kind == "var" || kind == "field" || kind == "value") tag = LiteApi::TagValue;
            else if (kind == "const") tag = LiteApi::TagConst;
            else if (kind == "struct") tag = LiteApi::TagStruct;
            else if (kind == "interface") tag = LiteApi::TagInterface;
            else if (kind == "package") tag = LiteApi::TagPackage;
            else if (kind == "type") tag = LiteApi::TagType;
            icon = ast->iconFromTagEnum(tag,true);
        }
        completer->appendChildItem(root,label,kind,detail,icon,true);
        QJsonArray additionalEdits = item.value("additionalTextEdits").toArray();
        if (!additionalEdits.isEmpty()) {
            m_completionAdditionalEdits[completer].insert(label,additionalEdits);
        }
        count++;
    }
    if (count) {
        completer->updateCompleterModel();
        completer->showPopup();
    }
}

void GoplsPlugin::addEditorActions(LiteApi::IEditor *editor)
{
    if (!isGoEditor(editor)) {
        return;
    }
    // Keep the backend commands available to custom shortcuts on Go documents.
    editor->widget()->addActions({m_definitionAction, m_referencesAction, m_renameAction,
                                  m_formatAction, m_organizeImportsAction});
}

void GoplsPlugin::requestLocations(const QString &method)
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!m_ready || !isGoEditor(editor) || !textEditor) {
        return;
    }
    if (method == "textDocument/references") {
        m_liteApp->editorManager()->saveAllEditors(false);
    }
    const bool definition = method == "textDocument/definition";
    if (definition) {
        cancelPendingDefinition();
    }
    changeDocument(editor);
    QTextCursor cursor = textEditor->textCursor();
    QJsonObject params{{"textDocument",QJsonObject{{"uri",documentUri(editor)}}},
                       {"position",QJsonObject{{"line",cursor.blockNumber()},{"character",cursor.positionInBlock()}}}};
    if (method == "textDocument/references") {
        params.insert("context",QJsonObject{{"includeDeclaration",true}});
    }
    int id = m_client->request(method,params);
    m_locationRequests.insert(id,method);
    if (definition) {
        m_pendingDefinition = id;
    } else {
        m_locationSearchText.insert(id,LiteApi::wordUnderCursor(cursor));
    }
}

void GoplsPlugin::cancelPendingDefinition()
{
    if (const int id = std::exchange(m_pendingDefinition, 0)) {
        m_locationRequests.remove(id);
        m_client->notify("$/cancelRequest", QJsonObject{{"id", id}});
    }
}

void GoplsPlugin::goToDefinition() { requestLocations("textDocument/definition"); }
void GoplsPlugin::findReferences() { requestLocations("textDocument/references"); }
void GoplsPlugin::findImplementations() { requestLocations("textDocument/implementation"); }

QString GoplsPlugin::markupText(const QJsonValue &value) const
{
    if (value.isString()) {
        return goplsMarkdownToText(value.toString());
    }
    if (value.isObject()) {
        QJsonObject object = value.toObject();
        QString text = object.value("value").toString();
        if (object.value("kind").toString() == "markdown") {
            text = goplsMarkdownToText(text);
        } else {
            text.replace("\\n", "\n");
            text.replace("\\r", "\r");
        }
        return text.trimmed();
    }
    if (value.isArray()) {
        QStringList parts;
        foreach (QJsonValue part, value.toArray()) {
            QString text = markupText(part);
            if (!text.isEmpty()) parts.append(text);
        }
        return parts.join("\n\n");
    }
    return QString();
}

void GoplsPlugin::hoverRequested(const QTextCursor &cursor, const QPoint &position, bool navigation)
{
    if (!m_useFeatures || !m_ready) {
        return;
    }
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (!m_liteApp->settings()->value(navigation ? GOPLS_MOUSE_NAVIGATION : GOPLS_MOUSE_INFO, true).toBool()) {
        return;
    }
    if (navigation) {
        if (!isGoEditor(editor)) {
            return;
        }
        QTextCursor requestCursor = cursor;
        requestCursor.setPosition(cursor.selectionStart());
        changeDocument(editor);
        QJsonObject params{{"textDocument",QJsonObject{{"uri",documentUri(editor)}}},
                           {"position",QJsonObject{{"line",requestCursor.blockNumber()},
                                                    {"character",requestCursor.positionInBlock()}}}};
        int id = m_client->request("textDocument/definition",params);
        m_locationRequests.insert(id,"textDocument/definition");
        m_locationSearchText.insert(id,LiteApi::wordUnderCursor(requestCursor));
        m_navigationEditors.insert(id,editor);
        m_navigationPositions.insert(id,position);
        m_navigationStarts.insert(id,cursor.selectionStart());
        m_navigationEnds.insert(id,cursor.selectionEnd());
        return;
    }
    requestHover(editor,cursor,position);
}

void GoplsPlugin::requestHover(LiteApi::IEditor *editor, const QTextCursor &cursor,
                               const QPoint &position, const QString &location)
{
    if (!isGoEditor(editor) || cursor.selectedText().trimmed().isEmpty()) {
        int oldId = m_pendingHovers.take(editor);
        if (oldId) {
            m_client->notify("$/cancelRequest",QJsonObject{{"id",oldId}});
            m_hintEditors.remove(oldId);
            m_hintPositions.remove(oldId);
        }
        return;
    }
    QTextCursor requestCursor = cursor;
    requestCursor.setPosition(cursor.selectionStart());
    QJsonObject params{{"textDocument",QJsonObject{{"uri",documentUri(editor)}}},
                       {"position",QJsonObject{{"line",requestCursor.blockNumber()},{"character",requestCursor.positionInBlock()}}}};
    changeDocument(editor);
    int oldId = m_pendingHovers.value(editor,0);
    if (oldId) {
        m_client->notify("$/cancelRequest",QJsonObject{{"id",oldId}});
        m_hintEditors.remove(oldId);
        m_hintPositions.remove(oldId);
    }
    int id = m_client->request("textDocument/hover",params);
    m_hintEditors.insert(id,editor);
    m_hintPositions.insert(id,{position, location});
    m_pendingHovers.insert(editor,id);
}

void GoplsPlugin::requestSignatureHelp(LiteApi::IEditor *editor)
{
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!textEditor) return;
    QTextCursor cursor = textEditor->textCursor();
    QJsonObject params{{"textDocument",QJsonObject{{"uri",documentUri(editor)}}},
                       {"position",QJsonObject{{"line",cursor.blockNumber()},{"character",cursor.positionInBlock()}}},
                       {"context",QJsonObject{{"triggerKind",2}}}};
    int id = m_client->request("textDocument/signatureHelp",params);
    QPlainTextEdit *plainTextEdit = LiteApi::getPlainTextEdit(editor);
    QPoint position;
    if (plainTextEdit) {
        position = plainTextEdit->mapToGlobal(plainTextEdit->cursorRect().bottomLeft());
    }
    m_hintEditors.insert(id,editor);
    m_hintPositions.insert(id,{position, {}});
}

void GoplsPlugin::clientNotification(const QString &method, const QJsonValue &paramsValue)
{
    if (!m_showDiagnostics || method != "textDocument/publishDiagnostics") {
        return;
    }
    QJsonObject params = paramsValue.toObject();
    QString fileName = QUrl(params.value("uri").toString()).toLocalFile();
    LiteApi::IEditor *editor = m_liteApp->editorManager()->findEditor(fileName,true);
    LiteApi::ILiteEditor *liteEditor = LiteApi::getLiteEditor(editor);
    if (!liteEditor) {
        return;
    }
    liteEditor->clearAllNavigateMark(LiteApi::EditorNavigateBad,"gopls");
    foreach (QJsonValue value, params.value("diagnostics").toArray()) {
        QJsonObject diagnostic = value.toObject();
        QJsonObject start = diagnostic.value("range").toObject().value("start").toObject();
        int severity = diagnostic.value("severity").toInt(2);
        LiteApi::EditorNaviagteType type = severity == 1 ? LiteApi::EditorNavigateError : LiteApi::EditorNavigateWarning;
        liteEditor->insertNavigateMark(start.value("line").toInt(),type,diagnostic.value("message").toString(),"gopls");
    }
}

struct GoplsTextEditGreater
{
    bool operator()(const QJsonValue &leftValue, const QJsonValue &rightValue) const {
        QJsonObject left = leftValue.toObject().value("range").toObject().value("start").toObject();
        QJsonObject right = rightValue.toObject().value("range").toObject().value("start").toObject();
        int leftLine = left.value("line").toInt();
        int rightLine = right.value("line").toInt();
        return leftLine == rightLine ? left.value("character").toInt() > right.value("character").toInt() : leftLine > rightLine;
    }
};

void GoplsPlugin::applyTextEdits(const QString &uri, QJsonArray edits)
{
    if (edits.isEmpty()) return;
    QList<QJsonValue> sortedEdits;
    foreach (QJsonValue edit, edits) sortedEdits.append(edit);
    std::sort(sortedEdits.begin(),sortedEdits.end(),GoplsTextEditGreater());
    QString fileName = QUrl(uri).toLocalFile();
    LiteApi::IEditor *editor = m_liteApp->editorManager()->findEditor(fileName,true);
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (textEditor) {
        QTextCursor cursor(textEditor->document());
        cursor.beginEditBlock();
        foreach (QJsonValue value, sortedEdits) {
            QJsonObject edit = value.toObject();
            QJsonObject range = edit.value("range").toObject();
            QJsonObject start = range.value("start").toObject();
            QJsonObject end = range.value("end").toObject();
            QTextBlock startBlock = textEditor->document()->findBlockByNumber(start.value("line").toInt());
            QTextBlock endBlock = textEditor->document()->findBlockByNumber(end.value("line").toInt());
            if (!startBlock.isValid() || !endBlock.isValid()) continue;
            cursor.setPosition(startBlock.position()+start.value("character").toInt());
            cursor.setPosition(endBlock.position()+end.value("character").toInt(),QTextCursor::KeepAnchor);
            cursor.insertText(edit.value("newText").toString());
        }
        cursor.endEditBlock();
        if (m_openDocuments.contains(editor)) {
            changeDocument(editor);
        }
        return;
    }

    QFile file(fileName);
    if (!file.open(QFile::ReadOnly)) return;
    QString text = QString::fromUtf8(file.readAll());
    file.close();
    foreach (QJsonValue value, sortedEdits) {
        QJsonObject edit = value.toObject();
        QJsonObject range = edit.value("range").toObject();
        QJsonObject start = range.value("start").toObject();
        QJsonObject end = range.value("end").toObject();
        QStringList lines = text.split('\n',Qt::KeepEmptyParts);
        int startOffset = 0;
        int endOffset = 0;
        for (int line = 0; line < start.value("line").toInt() && line < lines.size(); ++line) startOffset += lines.at(line).size()+1;
        for (int line = 0; line < end.value("line").toInt() && line < lines.size(); ++line) endOffset += lines.at(line).size()+1;
        startOffset += start.value("character").toInt();
        endOffset += end.value("character").toInt();
        text.replace(startOffset,endOffset-startOffset,edit.value("newText").toString());
    }
    if (file.open(QFile::WriteOnly|QFile::Truncate)) {
        file.write(text.toUtf8());
    }
}

void GoplsPlugin::applyWorkspaceEdit(const QJsonObject &workspaceEdit)
{
    QJsonObject changes = workspaceEdit.value("changes").toObject();
    foreach (QString uri, changes.keys()) applyTextEdits(uri,changes.value(uri).toArray());
    foreach (QJsonValue value, workspaceEdit.value("documentChanges").toArray()) {
        QJsonObject change = value.toObject();
        if (change.contains("edits")) {
            applyTextEdits(change.value("textDocument").toObject().value("uri").toString(),change.value("edits").toArray());
        }
    }
}

void GoplsPlugin::serverRequest(int id, const QString &method, const QJsonValue &params)
{
    if (method == "workspace/applyEdit") {
        applyWorkspaceEdit(params.toObject().value("edit").toObject());
        m_client->reply(id,QJsonObject{{"applied",true}});
    } else if (method == "workspace/configuration") {
        QJsonArray result;
        QJsonObject settings = goplsSettings();
        foreach (QJsonValue item, params.toObject().value("items").toArray()) {
            QString section = item.toObject().value("section").toString();
            if (section.isEmpty() || section == "gopls") {
                result.append(settings);
            } else {
                result.append(QJsonValue());
            }
        }
        m_client->reply(id,result);
    } else {
        m_client->reply(id,QJsonValue());
    }
}

void GoplsPlugin::renameSymbol()
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!m_ready || !isGoEditor(editor) || !textEditor) return;
    bool ok = false;
    QString oldName = LiteApi::wordUnderCursor(textEditor->textCursor());
    QString newName = QInputDialog::getText(m_liteApp->mainWindow(),tr("Rename Symbol"),tr("New name:"),QLineEdit::Normal,oldName,&ok);
    if (!ok || newName.isEmpty() || newName == oldName) return;
    changeDocument(editor);
    QTextCursor cursor = textEditor->textCursor();
    QJsonObject params{{"textDocument",QJsonObject{{"uri",documentUri(editor)}}},
                       {"position",QJsonObject{{"line",cursor.blockNumber()},{"character",cursor.positionInBlock()}}},
                       {"newName",newName}};
    int id = m_client->request("textDocument/rename",params);
    m_editRequests.insert(id,"rename");
    m_editRequestEditors.insert(id,editor);
}

void GoplsPlugin::formatDocument()
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!m_ready || !isGoEditor(editor) || !textEditor) return;
    changeDocument(editor);
    QJsonObject params{{"textDocument",QJsonObject{{"uri",documentUri(editor)}}},
                       {"options",QJsonObject{{"tabSize",4},{"insertSpaces",false}}}};
    int id = m_client->request("textDocument/formatting",params);
    m_editRequests.insert(id,"format");
    m_editRequestEditors.insert(id,editor);
}

void GoplsPlugin::organizeImports()
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!m_ready || !isGoEditor(editor) || !textEditor) return;
    changeDocument(editor);
    QJsonObject zero{{"line",0},{"character",0}};
    QJsonArray only;
    only.append("source.organizeImports");
    QJsonObject context{{"diagnostics",QJsonArray()},{"only",only}};
    QJsonObject params{{"textDocument",QJsonObject{{"uri",documentUri(editor)}}},
                       {"range",QJsonObject{{"start",zero},{"end",zero}}},
                       {"context",context}};
    int id = m_client->request("textDocument/codeAction",params);
    m_editRequests.insert(id,"organizeImports");
    m_editRequestEditors.insert(id,editor);
}

void GoplsPlugin::completionAccepted(const QString &text, const QString &, const QString &)
{
    QObject *completer = sender();
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    QJsonArray edits = m_completionAdditionalEdits[completer].take(text);
    if (editor && completer == m_completer && !edits.isEmpty()) applyTextEdits(documentUri(editor),edits);
}

void GoplsPlugin::workspaceChanged()
{
    if (!m_appLoaded || !m_useFeatures) {
        return;
    }
    cancelWorkspaceEnvironmentQuery();
    cancelPendingDefinition();
    m_ready = false;
    m_client->setProperty("liteideGoplsActive", false);
    if (m_client->isRunning()) {
        m_restartReason = QStringLiteral("workspace or Go environment changed");
        m_restartClient = true;
        m_client->stop();
    } else {
        startForCurrentEditor();
    }
}

void GoplsPlugin::environmentChanged(LiteApi::IEnv *)
{
    m_environmentReady = true;
    if (!m_appLoaded || !m_useFeatures) {
        return;
    }
    cancelWorkspaceEnvironmentQuery();
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (m_client->isRunning() && isGoEditor(editor)) {
        const QString directory = isDependencySource(editor) ? m_workspaceDirectory
                                                            : QFileInfo(editor->filePath()).absolutePath();
        resolveWorkspaceEnvironment(directory, LiteApi::getProjectGoEnvironment(m_liteApp, directory),
                                    [this](const QProcessEnvironment &environment) {
            if (m_environment != environment ||
                m_dependencySourceDirs != dependencySourceDirectories(m_liteApp, environment)) {
                workspaceChanged();
            }
        });
        return;
    }
    workspaceChanged();
}
