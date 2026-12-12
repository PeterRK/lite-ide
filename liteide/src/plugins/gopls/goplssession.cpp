#include "goplsplugin.h"
#include "goplsclient.h"
#include "gopls_global.h"
#include "liteenvapi/gotoolinstaller.h"
#include "liteeditorapi/liteeditorapi.h"
#include "fileutil/fileutil.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QSettings>
#include <QUrl>

QString GoplsPlugin::workspaceRoot() const
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (editor && !editor->filePath().isEmpty()) {
        return QFileInfo(editor->filePath()).absolutePath();
    }
    return QDir::currentPath();
}

QString GoplsPlugin::workspaceKey() const
{
    const QString root = workspaceRoot();
    QDir dir(root);
    const QString goWork = LiteApi::getSysEnvironment(m_liteApp).value("GOWORK");
    if (QDir::isAbsolutePath(goWork) && QFileInfo(goWork).isFile()) {
        return FileUtil::normalizedFilePath(goWork);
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
    return module.isEmpty() ? FileUtil::normalizedFilePath(root) : module;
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
    if (m_workspaceEnvironmentQuery.isRunning() && key == m_workspaceKey && directory == m_workspaceDirectory) {
        return;
    }
    m_workspaceEnvironmentQuery.cancel();

    QProcessEnvironment environment = LiteApi::getGoEnvironment(m_liteApp);
    const QString program = LiteApi::findGoTool(QStringLiteral("gopls"), environment, m_executablePath);
    if (program.isEmpty()) {
        if (!m_startFailed) {
            clientLog(m_executablePath.isEmpty()
                          ? tr("gopls was not found. Install it in Settings → Editor → Code Assistance.")
                          : tr("The configured gopls executable is unavailable: %1").arg(QDir::toNativeSeparators(m_executablePath)),
                      true);
        }
        setStartFailed(true);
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

    const auto start = [this, program, browsingDependency](const QProcessEnvironment &resolved) {
        startClient(program, resolved, browsingDependency);
    };
    if (!m_workspaceEnvironmentQuery.start(m_liteApp, directory, environment, start)) start(environment);
}

bool GoplsPlugin::canRetryStart() const
{
    return m_appLoaded && m_useFeatures && m_startFailed &&
           isGoEditor(m_liteApp->editorManager()->currentEditor());
}

void GoplsPlugin::installGopls()
{
    if (!m_executablePath.isEmpty() ||
        !LiteApi::findGoTool(QStringLiteral("gopls"), LiteApi::getGoEnvironment(m_liteApp)).isEmpty()) {
        retryStart();
        return;
    }
    QPointer<GoplsPlugin> self(this);
    LiteApi::installGoTool(m_liteApp, QStringLiteral("gopls"), QStringLiteral("golang.org/x/tools/gopls@latest"), [self] {
        if (self) {
            self->startForCurrentEditor();
            emit self->startFailureChanged();
        }
    });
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
    textDocument.insert("publishDiagnostics",QJsonObject{{"versionSupport",true}});
    textDocument.insert("synchronization",QJsonObject());
    capabilities.insert("textDocument",textDocument);
    QJsonObject workspace;
    workspace.insert("applyEdit",true);
    workspace.insert("configuration",true);
    capabilities.insert("workspace",workspace);

    QJsonObject params;
    params.insert("processId",qint64(QCoreApplication::applicationPid()));
    params.insert("clientInfo",QJsonObject{{"name","LiteIDE"},{"version",m_liteApp->ideVersion()}});
    const QString rootUri = QUrl::fromLocalFile(root).toString(QUrl::FullyEncoded);
    params.insert("rootUri",rootUri);
    params.insert("capabilities",capabilities);
    params.insert("initializationOptions",goplsSettings());
    params.insert("workspaceFolders",QJsonArray{QJsonObject{{"uri",rootUri},{"name",QFileInfo(root).fileName()}}});
    m_environment = environment;
    const auto dependencySourceDirs = dependencySourceDirectories(m_liteApp, m_environment);
    if (browsingDependency && m_dependencySourceDirs != dependencySourceDirs) {
        // The open dependency tab can still point into the old cache after an environment change.
        m_previousDependencySourceDirs += m_dependencySourceDirs;
        m_previousDependencySourceDirs.removeDuplicates();
    }
    m_dependencySourceDirs = dependencySourceDirs;
    m_client->start(program, root, environment, params);
}

void GoplsPlugin::clientInitialized()
{
    if (!m_appLoaded || !m_useFeatures || m_client->isStopping() || m_restartClient) {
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
    m_workspaceEnvironmentQuery.cancel();
    deactivateClient();
    m_openDocuments.clear();
    m_documentVersion = 0;
    if (m_completer) {
        LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
        if (editor) {
            configureCompleter(editor,false);
        }
        m_completer = 0;
    }
    m_completionRequests.clear();
    m_pendingCompletions.clear();
    m_pendingHovers.clear();
    m_hintRequests.clear();
    m_locationRequests.clear();
    m_pendingDefinition = 0;
    m_editRequests.clear();
    m_completionAdditionalEdits.clear();
    m_clickViewport.clear();
    m_metadataWarnings.clear();
    if (!m_restartClient && m_appLoaded) {
        const bool goEditor = isGoEditor(m_liteApp->editorManager()->currentEditor());
        setStartFailed(m_useFeatures && goEditor);
    }
    emit documentSymbolsAvailabilityChanged();
    if (m_restartClient) {
        m_restartClient = false;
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
    const QString path = LiteApi::goToolPath(m_liteApp, QStringLiteral("gopls"));
    const bool executableChanged = path != m_executablePath;
    if (executableChanged) {
        m_executablePath = path;
        m_loggedProgram = false;
        setStartFailed(false);
    }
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
        if (executableChanged) {
            workspaceChanged();
            emit startFailureChanged();
        } else if (diagnosticsChanged && m_ready) {
            sendGoplsSettings();
        }
        return;
    }
    m_useFeatures = enabled;
    if (!enabled) {
        setStartFailed(false);
        stopClient();
    }
    currentEditorChanged(m_liteApp->editorManager()->currentEditor());
}

void GoplsPlugin::deactivateClient()
{
    m_ready = false;
    setServerActionsEnabled(false);
    clearDiagnostics();
    m_client->setProperty("liteideGoplsActive", false);
}

void GoplsPlugin::stopClient(bool restart)
{
    m_workspaceEnvironmentQuery.cancel();
    cancelPendingDefinition();
    deactivateClient();
    m_restartClient = restart && m_client->isRunning();
    m_restartReason = m_restartClient ? QStringLiteral("workspace or Go environment changed") : QString();
    if (m_client->isRunning()) {
        m_client->stop();
    } else if (restart) {
        startForCurrentEditor();
    }
}

void GoplsPlugin::workspaceChanged()
{
    if (m_appLoaded && m_useFeatures) stopClient(true);
}

void GoplsPlugin::environmentChanged(LiteApi::IEnv *)
{
    m_environmentReady = true;
    if (!m_appLoaded || !m_useFeatures) {
        return;
    }
    m_workspaceEnvironmentQuery.cancel();
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (m_client->isRunning() && isGoEditor(editor)) {
        const QString directory = isDependencySource(editor) ? m_workspaceDirectory
                                                            : QFileInfo(editor->filePath()).absolutePath();
        const auto environment = LiteApi::getGoEnvironment(m_liteApp);
        const auto resolved = [this](const QProcessEnvironment &environment) {
            if (m_environment != environment ||
                m_dependencySourceDirs != dependencySourceDirectories(m_liteApp, environment)) {
                workspaceChanged();
            }
        };
        if (!m_workspaceEnvironmentQuery.start(m_liteApp, directory, environment, resolved)) resolved(environment);
        return;
    }
    workspaceChanged();
}
