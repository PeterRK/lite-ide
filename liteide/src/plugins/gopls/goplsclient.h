#ifndef GOPLSCLIENT_H
#define GOPLSCLIENT_H

#include <QObject>
#include <QHash>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>

class GoplsClient : public QObject
{
    Q_OBJECT
public:
    explicit GoplsClient(QObject *parent = 0);
    ~GoplsClient();

    void start(const QString &program, const QString &workingDirectory,
               const QProcessEnvironment &environment, const QJsonObject &initializeParams);
    void stop();
    bool isRunning() const;
    bool isStopping() const;
    int request(const QString &method, const QJsonValue &params);
    void notify(const QString &method, const QJsonValue &params = QJsonValue());
    void reply(int id, const QJsonValue &result);

signals:
    void initialized();
    void response(int id, const QString &method, const QJsonValue &result, const QJsonObject &error);
    void notification(const QString &method, const QJsonValue &params);
    void serverRequest(int id, const QString &method, const QJsonValue &params);
    void logMessage(const QString &message, bool error);
    void stopped();

private slots:
    void readOutput();
    void readError();
    void processFinished(int exitCode, QProcess::ExitStatus status);

private:
    void processStarted();
    void exitServer();
    void writeMessage(const QJsonObject &message);
    void dispatch(const QJsonObject &message);

    QProcess *m_process;
    QTimer m_startTimeout;
    QTimer m_initializeTimeout;
    QTimer m_stopTimeout;
    QTimer m_killTimeout;
    QByteArray m_buffer;
    QJsonObject m_initializeParams;
    QHash<int,QString> m_requests;
    int m_nextId;
    bool m_stopping;
};

#endif // GOPLSCLIENT_H
