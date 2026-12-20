#pragma once

#include "codexclient.h"
#include "assistantconversation.h"
#include <QJsonArray>
#include <QPointer>
#include <QSet>
#include <QWidget>

class AssistantModelPicker;
class AssistantSettings;
class AssistantTranscript;
class AssistantAttachments;
class QToolButton;
class QVBoxLayout;
class QHBoxLayout;
class QComboBox;
class QTreeWidget;
class QLabel;
class QMessageBox;
class QPlainTextEdit;
class QPushButton;
template<class T> class QFutureWatcher;

class AssistantPanel : public QWidget
{
    Q_OBJECT
public:
    AssistantPanel(AssistantSettings *settings, QWidget *parent);
    QSize sizeHint() const override;
    void openConnection();
    void settingsChanged(bool changedKey);
private:
    void updateControls();
    void applyChatFont();
    void resetConnection();
    void startConnection(const QString &key = {});
    void disconnected(const QString &error);
    void initializeConnection(const QString &version);
    void loadModels(const QString &cursor = {});
    void updateModelControls();
    void openLink(const QUrl &url);
    void newConversation();
    void buildProjectPicker(QHBoxLayout *layout);
    bool discardDraft();
    void buildSessionList(QVBoxLayout *layout);
    void listSessions(const QString &cursor = {});
    void resumeSession(const QString &id, const QString &cwd, bool paginated);
    void resetHistoryPages();
    void loadOlderTurns();
    void prependTurns(const QJsonArray &turns);
    QJsonArray takeRecentTurns();
    void restoreTurns(const QJsonArray &turns, bool resuming);
    void finishSessionResume();
    void replayNotifications();
    void loadSessionTurns(const QString &cursor = {});
    void showTranscript();
    QString workspace() const;
    void sendMessage();
    void startTurn(const QString &prompt, QJsonObject params);
    void steerTurn(const QString &prompt);
    void interrupt();
    void login();
    void notify(const QString &method, const QJsonObject &params);
    void renderItem(const QJsonObject &item, bool completed, bool historical = false);
    void approval(const QJsonValue &id, const QString &method, const QJsonObject &params);
    void showError(const QString &text);
    bool deepSeek() const;
    AssistantSettings *m_settings;
    QFutureWatcher<QString> *m_keyLookup = nullptr;
    CodexClient m_client;
    AssistantConversation m_conversation;
    AssistantModelPicker *m_picker;
    QComboBox *m_project, *m_connection, *m_model, *m_reviewer;
    QToolButton *m_new, *m_recent;
    QWidget *m_sessions;
    QTreeWidget *m_sessionList;
    QLabel *m_sessionTitle;
    QPushButton *m_more;
    QString m_sessionCursor, m_listWorkspace;
    int m_listGeneration = 0;
    int m_historyGeneration = 0;
    bool m_loadingHistory = false;
    QString m_historyCursor;
    QJsonArray m_bufferedHistory;
    QSet<QString> m_loadedHistoryTurns;
    QPushButton *m_connect, *m_login, *m_send, *m_stop, *m_diff;
    QLabel *m_status;
    AssistantTranscript *m_history;
    QPlainTextEdit *m_prompt;
    AssistantAttachments *m_attachments;
    QWidget *m_attachmentRow;
    QToolButton *m_attachFiles;
    bool m_supportsImages = false;
    bool m_canReadRequirements = false;
    bool m_configuredDeepSeek = false;
    QString m_program, m_providerOverride, m_provider, m_configuredModel, m_configuredSpeed;
    QString m_workspace, m_lastDiff;
    QString m_configuredEffort, m_configuredReviewer, m_selectedReviewer;
    QJsonValue m_configuredPolicy;
    QJsonValue m_initialPolicy;
    QJsonObject m_requirements;
    bool m_allowFast = true;
    bool m_signedIn = false;
    bool m_loginRequired = false;
    bool m_modelLoaded = false;
    QJsonArray m_models;
    QHash<QString, QString> m_fileChanges;
    QList<QPointer<QMessageBox>> m_approvals;
};
