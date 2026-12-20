#pragma once

#include <QHash>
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
    bool canInterrupt() const { return m_state == Running && !m_interruptPending; }
    bool canSteer() const { return m_state == Running && !m_interruptPending && !m_steerPending; }

    void disconnect()
    {
        *this = AssistantConversation();
    }

    void beginConnection() { m_state = Connecting; }
    void ready()
    {
        m_notifications.clear();
        m_snapshotAt.clear();
        m_resumingThread.clear();
        m_state = Ready;
    }

    void resume(QString id)
    {
        m_resumingThread = std::move(id);
        m_notifications.clear();
        m_snapshotAt.clear();
        m_state = Resuming;
    }
    void acceptResume()
    {
        m_thread = m_resumingThread;
        m_turn.clear();
    }
    bool matchesThread(const QString &id) const
    {
        return !id.isEmpty() && id == (m_state == Resuming ? m_resumingThread : m_thread);
    }
    void setThread(QString id)
    {
        m_thread = std::move(id);
        m_turn.clear();
        m_notifications.clear();
        m_snapshotAt.clear();
    }

    void recordResumedTurn(QString id) { m_turn = std::move(id); }
    void recordResumedMessage(const QString &id) { m_snapshotAt.insert(id, m_notifications.size()); }
    void finishResume()
    {
        m_resumingThread.clear();
        m_state = m_turn.isEmpty() ? Ready : Running;
    }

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

    void beginSteer() { m_steerPending = true; }
    void finishSteer() { m_steerPending = false; }
    void beginInterrupt() { m_interruptPending = true; }
    void interruptFailed() { m_interruptPending = false; }

    struct Notification {
        QString method;
        QJsonObject params;
    };
    bool deferNotification(const QString &method, const QJsonObject &params)
    {
        // Keep tool starts live so approval requests can show the proposed changes.
        const bool waitForSteer = m_steerPending && method != "item/started";
        if (m_state != Starting && m_state != Resuming && !waitForSteer) return false;
        m_notifications.append({method, params});
        return true;
    }
    QList<Notification> takeNotifications()
    {
        if (m_snapshotAt.isEmpty()) return std::exchange(m_notifications, {});

        // Restored message text can already include deltas received before the
        // history page. Keep newer deltas and the authoritative completed item.
        QList<Notification> pending;
        for (qsizetype i = 0; i < m_notifications.size(); ++i) {
            auto &event = m_notifications[i];
            if (event.method == "item/agentMessage/delta" &&
                i < m_snapshotAt.value(event.params.value("itemId").toString())) {
                continue;
            }
            pending.append(std::move(event));
        }
        m_notifications.clear();
        m_snapshotAt.clear();
        return pending;
    }

    bool acceptsTurnEvent(const QString &id) const
    {
        return m_state == Running && (id.isEmpty() || id == m_turn);
    }

    bool completeTurn(const QString &id)
    {
        if (id.isEmpty() || m_state != Running || m_turn != id) return false;
        m_interruptPending = false;
        m_turn.clear();
        m_state = Ready;
        return true;
    }

private:
    State m_state = Offline;
    bool m_steerPending = false;
    bool m_interruptPending = false;
    QString m_thread;
    QString m_turn;
    QString m_resumingThread;
    QList<Notification> m_notifications;
    QHash<QString, qsizetype> m_snapshotAt;
};
