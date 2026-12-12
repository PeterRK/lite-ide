#include "goplsplugin.h"
#include "workspaceedit.h"
#include "liteenvapi/gotoolinstaller.h"
#include "goplsclient.h"
#include "goplssearchresults.h"
#include "liteenvapi/liteenvapi.h"
#include "golangastoptionfactory.h"
#include "golangsymbol.h"
#include "gosymbolicon.h"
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
#include <QRegularExpression>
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
    static const QRegularExpression linkPattern(R"(\[([^\]]+)\]\([^)]*\))");
    static const QRegularExpression bulletPattern(R"(^\s*[-*+]\s+)");
    static const QRegularExpression pkgDocPattern(R"(^\s*\[.* on pkg\.go\.dev\]\([^)]*\)\s*\z)");
    foreach (QString line, lines) {
        QString trimmed = line.trimmed();
        if (trimmed.startsWith("```")) {
            inCodeBlock = !inCodeBlock;
            continue;
        }
        if (!inCodeBlock) {
            if (pkgDocPattern.match(line).hasMatch()) {
                continue;
            }
            if (trimmed == "---" || trimmed == "***" || trimmed == "___") {
                line.clear();
            }
            line.replace(linkPattern, QStringLiteral("\\1"));
            line.replace("**", "");
            line.replace("__", "");
            line.replace("`", "");
            const auto bullet = bulletPattern.match(line);
            if (bullet.hasMatch()) {
                line.remove(0, bullet.capturedLength());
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
    , m_renameAction(0), m_organizeImportsAction(0), m_appLoaded(false), m_loggedProgram(false), m_useFeatures(false), m_showDiagnostics(false)
{
}

GoplsPlugin::~GoplsPlugin()
{
    m_workspaceEnvironmentQuery.cancel();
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
    m_executablePath = LiteApi::goToolPath(app, QStringLiteral("gopls"));
    app->optionManager()->addFactory(new GoplsOptionFactory(app,this));
    app->optionManager()->addFactory(new GolangAstOptionFactory(app,this));
    if (auto *manager = LiteApi::getQuickOpenManager(app)) {
        if (auto *symbols = manager->registerQuickOpenMimeType("@")) {
            symbols->addAdapter(new GolangSymbolFactory(app, this));
        }
    }
    m_client = new GoplsClient(this);
    m_searchResults = new GoplsSearchResults(this);
    LiteApi::IFileSearchManager *searchManager = LiteApi::getFileSearchManager(app);
    if (searchManager) {
        searchManager->addFileSearch(m_searchResults);
    }
    LiteApi::IActionContext *actions = app->actionManager()->getActionContext(this,"Gopls");
    m_definitionAction = new QAction(this);
    m_referencesAction = new QAction(this);
    m_implementationAction = new QAction(tr("Find All Implementations (gopls)"),this);
    m_renameAction = new QAction(this);
    m_organizeImportsAction = new QAction(tr("Organize Imports (gopls)"),this);
    actions->regAction(m_implementationAction,"Implementation","");
    m_organizeImportsAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    actions->regAction(m_organizeImportsAction, "OrganizeImports", "Ctrl+Alt+I");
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
    connect(m_organizeImportsAction,SIGNAL(triggered()),this,SLOT(organizeImports()));
    app->extension()->addObject("LiteApi.IGoplsService",m_client);
    app->extension()->addObject("LiteApi.GoplsDefinitionAction",m_definitionAction);
    app->extension()->addObject("LiteApi.GoplsReferencesAction",m_referencesAction);
    app->extension()->addObject("LiteApi.GoplsRenameAction",m_renameAction);
    connect(app,SIGNAL(loaded()),this,SLOT(appLoaded()));
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        m_appLoaded = false;
        m_restartClient = false;
        m_workspaceEnvironmentQuery.cancel();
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
                            m_renameAction, m_organizeImportsAction}) {
        action->setEnabled(enabled);
    }
}

void GoplsPlugin::clearDiagnostics()
{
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
    return QUrl::fromLocalFile(QFileInfo(editor->filePath()).absoluteFilePath()).toString(QUrl::FullyEncoded);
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
    static const QRegularExpression identifier("[A-Za-z_][A-Za-z0-9_.]*");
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
        auto matches = identifier.globalMatch(expr);
        while (matches.hasNext()) {
            const auto match = matches.next();
            QString tag = match.captured();
            const auto start = match.capturedStart();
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
            m_workspaceEnvironmentQuery.cancel();
        }
        return;
    }
    if (!m_client->isRunning()) {
        startForCurrentEditor();
        return;
    }
    if (m_client->isStopping()) {
        m_restartClient = true;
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
    if (!isGoEditor(editor)) {
        return;
    }
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!textEditor) {
        return;
    }
    const QString uri = documentUri(editor);
    const auto previous = m_openDocuments.constFind(editor);
    if (previous != m_openDocuments.cend()) {
        if (previous->uri == uri) {
            return;
        }
        // Save As can change the URI without replacing the editor or changing its revision.
        closeDocument(editor);
        if (m_locationRequests.value(m_pendingDefinition).editor == editor) {
            cancelPendingDefinition();
        }
        m_completionRequests.remove(m_pendingCompletions.take(editor));
        m_pendingHovers.remove(editor);
        m_hintRequests.removeIf([editor](const auto &entry) { return entry.value().editor == editor; });
        m_locationRequests.removeIf([editor](const auto &entry) { return entry.value().editor == editor; });
        m_editRequests.removeIf([editor](const auto &entry) { return entry.value().editor == editor; });
        if (auto *completer = LiteApi::findExtensionObject<LiteApi::ICompleter *>(editor, "LiteApi.ICompleter")) {
            m_completionAdditionalEdits.remove(completer);
            completer->hidePopup();
        }
    }
    QString text = QString::fromUtf8(textEditor->utf8Data());
    // Reopening a URI must not reuse a version that still has diagnostics in flight.
    const OpenDocument document{uri, ++m_documentVersion};
    QJsonObject textDocument;
    textDocument.insert("uri",document.uri);
    textDocument.insert("languageId","go");
    textDocument.insert("version",document.version);
    textDocument.insert("text",text);
    m_client->notify("textDocument/didOpen",QJsonObject{{"textDocument",textDocument}});
    m_openDocuments.insert(editor, document);
}

void GoplsPlugin::closeDocument(LiteApi::IEditor *editor)
{
    const auto document = m_openDocuments.find(editor);
    if (document == m_openDocuments.end()) return;
    m_client->notify("textDocument/didClose",QJsonObject{{"textDocument",QJsonObject{{"uri",document->uri}}}});
    m_openDocuments.erase(document);
    if (auto *liteEditor = LiteApi::getLiteEditor(editor)) {
        liteEditor->clearAllNavigateMark(LiteApi::EditorNavigateBad, "gopls");
    }
}

void GoplsPlugin::reloadDocument(LiteApi::IEditor *editor)
{
    const auto document = m_openDocuments.constFind(editor);
    if (!m_client->isRunning() || document == m_openDocuments.cend()) {
        return;
    }
    if (document->uri == documentUri(editor)) {
        closeDocument(editor);
    }
    openDocument(editor);
}

void GoplsPlugin::changeDocument(LiteApi::IEditor *editor)
{
    auto document = m_openDocuments.find(editor);
    if (document == m_openDocuments.end() || document->uri != documentUri(editor)) {
        openDocument(editor);
        return;
    }
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!textEditor) {
        return;
    }
    QJsonObject identifier;
    identifier.insert("uri",document->uri);
    document->version = ++m_documentVersion;
    identifier.insert("version",document->version);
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
    openDocument(editor);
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
    closeDocument(editor);
    if (editor == m_liteApp->editorManager()->currentEditor()) {
        cancelPendingDefinition();
        m_completer = 0;
    }
    int requestId = m_pendingCompletions.take(editor);
    m_completionRequests.remove(requestId);
    int hoverId = m_pendingHovers.take(editor);
    if (hoverId) {
        m_client->notify("$/cancelRequest",QJsonObject{{"id",hoverId}});
        m_hintRequests.remove(hoverId);
    }
    QObject *viewport = m_hoverViewports.key(editor,0);
    if (viewport) {
        viewport->removeEventFilter(this);
        m_hoverViewports.remove(viewport);
    }
    disconnect(editor,0,this,0);

    if (isGoEditor(editor) && (m_client->isRunning() || m_workspaceEnvironmentQuery.isRunning())) {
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
            stopClient();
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
        m_completionRequests.remove(oldId);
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
    m_completionRequests.insert(id, {editor, prefix, root, textEditor->document()->revision()});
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
    if (method == "textDocument/rename" || method == "textDocument/codeAction") {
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
    const auto request = m_editRequests.take(id);
    const auto *textEditor = LiteApi::getTextEditor(request.editor);
    if (!textEditor || documentUri(request.editor) != request.uri ||
        textEditor->document()->revision() != request.revisions.value(request.uri, -1)) {
        if (textEditor) clientLog(tr("The document changed before the Go edit could be applied."), true);
        return;
    }
    QString failure;
    if (!error.isEmpty()) {
        clientLog(error.value("message").toString(),true);
        return;
    }
    if (method == "textDocument/rename") {
        failure = applyWorkspaceEdit(result.toObject(), request.revisions);
    } else {
        QJsonArray actions = result.toArray();
        for (const auto &value : actions) {
            QJsonObject action = value.toObject();
            if (action.contains("edit")) {
                failure = applyWorkspaceEdit(action.value("edit").toObject(), request.revisions);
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
    if (!failure.isEmpty()) clientLog(failure, true);
}

void GoplsPlugin::handleLocationResponse(int id, const QJsonValue &result, const QJsonObject &error)
{
    const auto request = m_locationRequests.take(id);
    if (id == m_pendingDefinition) m_pendingDefinition = 0;
    const auto *textEditor = LiteApi::getTextEditor(request.editor);
    if (!textEditor || textEditor->document()->revision() != request.revision) return;
    const bool isEditorLink = request.linkStart >= 0;
    auto *navigationEditor = isEditorLink ? request.editor.data() : nullptr;
    if (isEditorLink && navigationEditor != m_liteApp->editorManager()->currentEditor()) return;
    QJsonArray locations = result.isArray() ? result.toArray() : QJsonArray{result};
    if (!error.isEmpty()) {
        clientLog(error.value("message").toString(),true);
        return;
    }
    if (request.method == "textDocument/definition") {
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
                link.linkTextStart = request.linkStart;
                link.linkTextEnd = request.linkEnd;
                link.cursorPos = request.linkPosition;
                link.showNav = true;
                link.targetFileName = QUrl(uri).toLocalFile();
                link.targetLine = start.value("line").toInt();
                link.targetColumn = start.value("character").toInt();
                liteEditor->showLink(link);
                if (m_liteApp->settings()->value(GOPLS_MOUSE_INFO, true).toBool()) {
                    auto *view = LiteApi::getPlainTextEdit(navigationEditor);
                    if (view && request.linkEnd < view->document()->characterCount()) {
                        QTextCursor cursor(view->document());
                        cursor.setPosition(request.linkStart);
                        cursor.setPosition(request.linkEnd, QTextCursor::KeepAnchor);
                        const QString location = QString("> %1:%2:%3")
                            .arg(link.targetFileName).arg(link.targetLine + 1).arg(link.targetColumn + 1);
                        requestHover(navigationEditor, cursor, view->viewport()->mapToGlobal(request.linkPosition), location);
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
            bool references = request.method == "textDocument/references";
            m_searchResults->setReplaceMode(false,!references);
            manager->setCurrentSearch(m_searchResults);
            m_searchResults->showLocations(references ? tr("All References") : tr("Implementations"),
                                           request.searchText,locations,false,!references);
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
    const auto hint = m_hintRequests.take(id);
    auto *editor = hint.editor.data();
    if (method == "textDocument/hover") {
        if (!editor || m_pendingHovers.value(editor) != id) {
            return;
        }
        m_pendingHovers.remove(editor);
    }
    const auto *textEditor = LiteApi::getTextEditor(editor);
    if (!textEditor || hint.revision != textEditor->document()->revision()) return;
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
    const auto request = m_completionRequests.take(id);
    auto *editor = request.editor.data();
    if (!editor || m_pendingCompletions.value(editor) != id) {
        return;
    }
    m_pendingCompletions.remove(editor);
    if (!error.isEmpty() || m_liteApp->editorManager()->currentEditor() != editor) {
        return;
    }
    LiteApi::ICompleter *completer = LiteApi::findExtensionObject<LiteApi::ICompleter*>(editor,"LiteApi.ICompleter");
    const auto *textEditor = LiteApi::getTextEditor(editor);
    if (!completer || !textEditor || completer->completionPrefix() != request.prefix ||
        textEditor->document()->revision() != request.revision) {
        return;
    }
    QJsonArray items = result.isArray() ? result.toArray() : result.toObject().value("items").toArray();
    QStandardItem *root = completer->findRoot(request.root);
    completer->clearChildItem(root);
    m_completionAdditionalEdits[completer].clear();
    int count = 0;
    for (const auto &value : items) {
        QJsonObject item = value.toObject();
        QString label = item.value("label").toString();
        QString kind = completionKind(item.value("kind").toInt());
        QString detail = item.value("detail").toString();
        if (label.isEmpty()) {
            continue;
        }
        QIcon icon;
        if (kind == "func") icon = goSymbolIcon(GoSymbolKind::Function);
        else if (kind == "var" || kind == "field" || kind == "value") icon = goSymbolIcon(GoSymbolKind::Variable);
        else if (kind == "const") icon = goSymbolIcon(GoSymbolKind::Constant);
        else if (kind == "struct") icon = goSymbolIcon(GoSymbolKind::Struct);
        else if (kind == "interface") icon = goSymbolIcon(GoSymbolKind::Interface);
        else if (kind == "package") icon = goSymbolIcon(GoSymbolKind::Package);
        else if (kind == "type") icon = goSymbolIcon(GoSymbolKind::Type);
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
    editor->widget()->addActions({m_definitionAction, m_referencesAction, m_renameAction,
                                  m_organizeImportsAction});
}

void GoplsPlugin::requestLocations(const QString &method)
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!m_ready || !isGoEditor(editor) || !textEditor) {
        return;
    }
    if (method == "textDocument/references" && !m_liteApp->editorManager()->saveAllEditors(false)) {
        return;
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
    m_locationRequests.insert(id, {method, editor, textEditor->document()->revision(),
                                   definition ? QString() : LiteApi::wordUnderCursor(cursor), {}});
    if (definition) m_pendingDefinition = id;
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
        for (const auto &part : value.toArray()) {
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
        m_locationRequests.insert(id, {"textDocument/definition", editor, cursor.document()->revision(),
                                       {}, position, cursor.selectionStart(), cursor.selectionEnd()});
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
            m_hintRequests.remove(oldId);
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
        m_hintRequests.remove(oldId);
    }
    int id = m_client->request("textDocument/hover",params);
    m_hintRequests.insert(id, {editor, position, location, cursor.document()->revision()});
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
    m_hintRequests.insert(id, {editor, position, {}, textEditor->document()->revision()});
}

void GoplsPlugin::clientNotification(const QString &method, const QJsonValue &paramsValue)
{
    const QJsonObject params = paramsValue.toObject();
    if (method == "window/showMessage") {
        const int type = params.value("type").toInt();
        if (type == 1 || type == 2) {
            m_liteApp->appendLog("Gopls", params.value("message").toString(), type == 1);
        }
        return;
    }
    if (!m_ready || !m_showDiagnostics || method != "textDocument/publishDiagnostics") {
        return;
    }
    const QString fileName = QUrl(params.value("uri").toString()).toLocalFile();
    if (fileName.isEmpty()) return;
    auto *editor = m_liteApp->editorManager()->findEditor(fileName, true);
    auto *liteEditor = LiteApi::getLiteEditor(editor);
    if (!liteEditor) return;

    const auto document = m_openDocuments.constFind(editor);
    const QUrl uri(document == m_openDocuments.cend() ? documentUri(editor) : document->uri);
#ifdef Q_OS_WIN
    if (fileName.compare(uri.toLocalFile(), Qt::CaseInsensitive) != 0) return;
#else
    if (fileName != uri.toLocalFile()) return;
#endif
    const auto version = params.value("version");
    if (!version.isUndefined() && !version.isNull()) {
        if (document == m_openDocuments.cend() || version.toInt(-1) != document->version) return;
    } else if (editor->isModified()) {
        // gopls omits the version when diagnostics describe the on-disk file.
        return;
    }
    liteEditor->clearAllNavigateMark(LiteApi::EditorNavigateBad, "gopls");
    const auto diagnostics = params.value("diagnostics").toArray();
    for (const auto &value : diagnostics) {
        const auto diagnostic = value.toObject();
        const auto start = diagnostic.value("range").toObject().value("start").toObject();
        const auto type = diagnostic.value("severity").toInt(2) == 1
            ? LiteApi::EditorNavigateError : LiteApi::EditorNavigateWarning;
        liteEditor->insertNavigateMark(start.value("line").toInt(), type, diagnostic.value("message").toString(), "gopls");
    }
}

QString GoplsPlugin::applyTextEdits(const QString &uri, const QJsonArray &edits)
{
    return applyWorkspaceEdit(QJsonObject{{"changes", QJsonObject{{uri, edits}}}});
}

QString GoplsPlugin::applyWorkspaceEdit(const QJsonObject &workspaceEdit, const QHash<QString, int> &revisions)
{
    const auto protectedRoot = LiteApi::readOnlyGoRoot(m_liteApp);
    return GoWorkspace::applyEdit(workspaceEdit, [this, &revisions, &protectedRoot](const QString &path) {
        GoWorkspace::Target target;
        auto *editor = m_liteApp->editorManager()->findEditor(path, true);
        target.readOnly = FileUtil::isUnderDirectory(path, protectedRoot);
        if (editor) {
            auto *textEditor = LiteApi::getTextEditor(editor);
            target.document = textEditor ? textEditor->document() : nullptr;
            target.readOnly |= !target.document || editor->isReadOnly();
            const auto open = m_openDocuments.constFind(editor);
            if (open != m_openDocuments.cend()) target.version = open->version;
            target.expectedRevision = revisions.value(documentUri(editor), -1);
        }
        return target;
    });
}

void GoplsPlugin::serverRequest(int id, const QString &method, const QJsonValue &params)
{
    if (method == "workspace/applyEdit") {
        const auto edit = params.toObject().value("edit");
        const auto failure = edit.isObject() ? applyWorkspaceEdit(edit.toObject()) : tr("Unsupported Go workspace edit.");
        QJsonObject result{{"applied", failure.isEmpty()}};
        if (!failure.isEmpty()) {
            result.insert("failureReason", failure);
            clientLog(failure, true);
        }
        m_client->reply(id, result);
    } else if (method == "workspace/configuration") {
        QJsonArray result;
        QJsonObject settings = goplsSettings();
        for (const auto &item : params.toObject().value("items").toArray()) {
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

void GoplsPlugin::requestDocumentEdit(LiteApi::IEditor *editor, const QString &method, const QJsonObject &params)
{
    EditRequest request{editor, documentUri(editor), {}};
    for (auto it = m_openDocuments.cbegin(); it != m_openDocuments.cend(); ++it) {
        if (auto *text = LiteApi::getTextEditor(it.key()))
            request.revisions.insert(it->uri, text->document()->revision());
    }
    m_editRequests.insert(m_client->request(method, params), std::move(request));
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
    requestDocumentEdit(editor, "textDocument/rename", params);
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
    requestDocumentEdit(editor, "textDocument/codeAction", params);
}

void GoplsPlugin::completionAccepted(const QString &text, const QString &, const QString &)
{
    QObject *completer = sender();
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    QJsonArray edits = m_completionAdditionalEdits[completer].take(text);
    if (editor && completer == m_completer && !edits.isEmpty()) {
        const auto failure = applyTextEdits(documentUri(editor), edits);
        if (!failure.isEmpty()) clientLog(failure, true);
    }
}
