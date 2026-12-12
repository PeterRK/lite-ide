#ifndef GOPLSPLUGIN_H
#define GOPLSPLUGIN_H

#include "liteapi/liteapi.h"
#include "liteenvapi/liteenvapi.h"
#include "liteenvapi/gotoolchainquery.h"
#include <QHash>
#include <QJsonArray>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QTextCursor>
#include <QPoint>
#include <QtPlugin>

class GoplsClient;
class GoplsSearchResults;
class QAction;
class QEvent;
namespace LiteApi { class ICompleter; }

class GoplsPlugin : public LiteApi::IPlugin
{
    Q_OBJECT
public:
    GoplsPlugin();
    ~GoplsPlugin();
    bool load(LiteApi::IApplication *app) override;
    bool documentSymbolsAvailable() const;
    int requestDocumentSymbols(LiteApi::IEditor *editor);
    bool canRetryStart() const;
    void retryStart();
    void installGopls();

signals:
    void startFailureChanged();
    void documentSymbolsReady(int id, const QJsonArray &symbols, bool success);
    void documentSymbolsAvailabilityChanged();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private slots:
    void appLoaded();
    void clientInitialized();
    void clientStopped();
    void clientLog(const QString &message, bool error);
    void editorCreated(LiteApi::IEditor *editor);
    void currentEditorChanged(LiteApi::IEditor *editor);
    void editorAboutToClose(LiteApi::IEditor *editor);
    void editorSaved(LiteApi::IEditor *editor);
    void completionRequested(QTextCursor cursor, QString prefix, bool force);
    void clientResponse(int id, const QString &method, const QJsonValue &result, const QJsonObject &error);
    void goToDefinition();
    void findReferences();
    void findImplementations();
    void clientNotification(const QString &method, const QJsonValue &params);
    void hoverRequested(const QTextCursor &cursor, const QPoint &position, bool navigation);
    void serverRequest(int id, const QString &method, const QJsonValue &params);
    void renameSymbol();
    void organizeImports();
    void completionAccepted(const QString &text, const QString &kind, const QString &info);
    void workspaceChanged();
    void environmentChanged(LiteApi::IEnv *environment);
    void applyOption(const QString &option);

private:
    void startForCurrentEditor();
    void deactivateClient();
    void stopClient(bool restart = false);
    void setStartFailed(bool failed);
    void startClient(const QString &program, const QProcessEnvironment &environment, bool browsingDependency);
    void setServerActionsEnabled(bool enabled);
    void clearDiagnostics();
    QString workspaceRoot() const;
    QString workspaceKey() const;
    bool isDependencySource(LiteApi::IEditor *editor) const;
    bool isGoEditor(LiteApi::IEditor *editor) const;
    QString documentUri(LiteApi::IEditor *editor) const;
    void openDocument(LiteApi::IEditor *editor);
    void closeDocument(LiteApi::IEditor *editor);
    void reloadDocument(LiteApi::IEditor *editor);
    void changeDocument(LiteApi::IEditor *editor);
    void editorContentsChanged(LiteApi::IEditor *editor);
    void configureCompleter(LiteApi::IEditor *editor, bool enabled);
    QJsonObject goplsSettings() const;
    QStringList parseCustomBuildTags(const QString &source) const;
    bool setBuildTags(const QStringList &tags);
    bool applyEditorBuildTags(LiteApi::IEditor *editor, bool send);
    void resetStandaloneTags();
    void sendGoplsSettings();
    void handleMissingPackageMetadata(const QString &uri);
    QString completionKind(int kind) const;
    void handleEditResponse(int id, const QString &method, const QJsonValue &result, const QJsonObject &error);
    void handleLocationResponse(int id, const QJsonValue &result, const QJsonObject &error);
    void handleHintResponse(int id, const QString &method, const QJsonValue &result, const QJsonObject &error);
    void handleCompletionResponse(int id, const QJsonValue &result, const QJsonObject &error);
    void requestLocations(const QString &method);
    void cancelPendingDefinition();
    void navigateToDefinition(const QString &fileName, int line, int column);
    void addEditorActions(LiteApi::IEditor *editor);
    void requestSignatureHelp(LiteApi::IEditor *editor);
    void requestHover(LiteApi::IEditor *editor, const QTextCursor &cursor,
                      const QPoint &position, const QString &location = {});
    QString markupText(const QJsonValue &value) const;
    void requestDocumentEdit(LiteApi::IEditor *editor, const QString &method, const QJsonObject &params);
    QString applyWorkspaceEdit(const QJsonObject &workspaceEdit, const QHash<QString, int> &revisions = {});
    QString applyTextEdits(const QString &uri, const QJsonArray &edits);

    LiteApi::IApplication *m_liteApp;
    GoplsClient *m_client;
    LiteApi::ICompleter *m_completer;
    struct OpenDocument {
        QString uri;
        int version;
    };
    QHash<LiteApi::IEditor *, OpenDocument> m_openDocuments;
    int m_documentVersion = 0;
    bool m_ready;
    bool m_restartClient;
    struct CompletionRequest {
        QPointer<LiteApi::IEditor> editor;
        QString prefix;
        QString root;
        int revision = -1;
    };
    QHash<int,CompletionRequest> m_completionRequests;
    QHash<LiteApi::IEditor*,int> m_pendingCompletions;
    struct LocationRequest {
        QString method;
        QPointer<LiteApi::IEditor> editor;
        int revision = -1;
        QString searchText;
        QPoint linkPosition;
        int linkStart = -1;
        int linkEnd = -1;
    };
    QHash<int,LocationRequest> m_locationRequests;
    int m_pendingDefinition = 0;
    QPointer<QObject> m_clickViewport;
    QPoint m_clickPosition;
    GoplsSearchResults *m_searchResults;
    QAction *m_hoverAction = nullptr;
    QAction *m_definitionAction;
    QAction *m_referencesAction;
    QAction *m_implementationAction;
    struct HintRequest {
        QPointer<LiteApi::IEditor> editor;
        QPoint position;
        QString location;
        int revision = -1;
    };
    QHash<int,HintRequest> m_hintRequests;
    QHash<LiteApi::IEditor*,int> m_pendingHovers;
    QHash<QObject*,LiteApi::IEditor*> m_hoverViewports;
    QAction *m_renameAction;
    QAction *m_organizeImportsAction;
    struct EditRequest {
        QPointer<LiteApi::IEditor> editor;
        QString uri;
        QHash<QString, int> revisions;
    };
    QHash<int,EditRequest> m_editRequests;
    QHash<QObject*,QHash<QString,QJsonArray> > m_completionAdditionalEdits;
    bool m_appLoaded;
    bool m_loggedProgram;
    bool m_useFeatures;
    bool m_showDiagnostics;
    bool m_startFailed = false;
    bool m_environmentReady = false;
    QString m_executablePath;
    LiteApi::GoToolchainQuery m_workspaceEnvironmentQuery;
    QProcessEnvironment m_environment;
    QString m_workspaceKey;
    QString m_workspaceDirectory;
    QString m_definitionNavigationFile;
    QHash<LiteApi::IEditor*,QString> m_dependencyDefinitionFiles;
    QStringList m_dependencySourceDirs;
    QStringList m_previousDependencySourceDirs;
    QString m_restartReason;
    QSet<QString> m_metadataWarnings;
    QStringList m_standaloneTags;
    QStringList m_buildTags;
};

class PluginFactory : public LiteApi::PluginFactoryT<GoplsPlugin>
{
    Q_OBJECT
    Q_INTERFACES(LiteApi::IPluginFactory)
    Q_PLUGIN_METADATA(IID "liteide.GoplsPlugin")
};

#endif // GOPLSPLUGIN_H
