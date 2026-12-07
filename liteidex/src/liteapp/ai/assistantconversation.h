#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <utility>

class AssistantConversation
{
public:
    enum State { Offline, Connecting, Ready, Resuming, Starting, Running };

    State state() const { return m_state; }
    const QString &thread() const { return m_thread; }
    const QString &turn() const { return m_turn; }
    bool turning() const { return m_state == Starting || m_state == Running; }

    void disconnect()
    {
        *this = AssistantConversation();
    }

    void beginConnection() { m_state = Connecting; }
    void ready()
    {
        m_notifications.clear();
        m_state = Ready;
    }

    void resume() { m_state = Resuming; }
    void setThread(QString id)
    {
        m_thread = std::move(id);
        m_turn.clear();
        m_notifications.clear();
    }

    void recordResumedTurn(QString id) { m_turn = std::move(id); }
    void finishResume() { m_state = m_turn.isEmpty() ? Ready : Running; }

    void beginTurn()
    {
        m_notifications.clear();
        m_state = Starting;
    }

    void acceptTurn(QString id)
    {
        m_turn = std::move(id);
        m_state = Running;
    }

    struct Notification {
        QString method;
        QJsonObject params;
    };
    bool deferNotification(const QString &method, const QJsonObject &params)
    {
        if (m_state != Starting) return false;
        m_notifications.append({method, params});
        return true;
    }
    QList<Notification> takeNotifications() { return std::exchange(m_notifications, {}); }

    bool completeTurn(const QString &id)
    {
        if (id.isEmpty() || m_state != Running || m_turn != id) return false;
        m_turn.clear();
        m_state = Ready;
        return true;
    }

private:
    State m_state = Offline;
    QString m_thread;
    QString m_turn;
    QList<Notification> m_notifications;
};
