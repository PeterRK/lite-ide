#pragma once

#include <QJsonObject>
#include <QProcess>
#include <QTimer>
#include <functional>
#include <optional>

class CodexClient : public QObject
{
    Q_OBJECT
public:
    explicit CodexClient(QObject *parent);
    ~CodexClient() override;
    using Reply = std::function<void(const QJsonObject &, const QString &)>;
    static void launch(QProcess *process, const QString &program, QStringList arguments);
    void start(const QString &program, const QStringList &arguments, const QProcessEnvironment &environment, const QString &workspace);
    void stop();
    void request(const QString &method, const QJsonObject &params, Reply reply);
    void answer(const QJsonValue &id, const QJsonObject &result);
signals:
    void ready(const QString &version);
    void failed(const QString &error);
    void notification(const QString &method, const QJsonObject &params);
    void serverRequest(const QJsonValue &id, const QString &method, const QJsonObject &params);
private:
    struct Launch {
        QString program;
        QStringList arguments;
        QProcessEnvironment environment;
        QString workspace;
    };

    void launchPending();
    void finishStopping(QProcess *process);
    void send(const QJsonObject &message);
    void readMessages(QProcess *source);
    void fail(const QString &reason);
    QProcess *m_process = nullptr;
    QProcess *m_stopping = nullptr;
    std::optional<Launch> m_pendingLaunch;
    QTimer m_timeout;
    QByteArray m_buffer, m_startupError;
    QHash<int, Reply> m_pending;
    int m_sequence = 0;
};
