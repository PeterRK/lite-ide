#pragma once

#include <QJsonObject>
#include <QProcess>
#include <QTimer>
#include <functional>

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
    void send(const QJsonObject &message);
    void readMessages();
    void fail(const QString &reason);
    QProcess *m_process = nullptr;
    QTimer m_timeout;
    QByteArray m_buffer, m_startupError;
    QHash<int, Reply> m_pending;
    int m_sequence = 0;
};
