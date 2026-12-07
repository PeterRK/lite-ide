#pragma once

#include <QHash>
#include <QIcon>
#include <QScrollArea>

class QVBoxLayout;
class QTextBrowser;
class QToolButton;
class QTimer;

class AssistantTranscript : public QScrollArea
{
    Q_OBJECT
public:
    explicit AssistantTranscript(QWidget *parent = nullptr);
    void clear();
    void userMessage(const QString &text, const QList<QPair<QString, QIcon>> &attachments);
    void assistantMessage(const QString &id, const QString &text, bool complete);
    void activity(const QString &id, const QString &title, const QString &detail);
    void finishTurn();
signals:
    void linkActivated(const QUrl &url);
protected:
    void changeEvent(QEvent *event) override;
private:
    void syncTheme();
    struct Reply {
        QTextBrowser *view;
        QString text;
        bool dirty;
    };
    void renderPending();
    QTextBrowser *newTextView();
    QWidget *m_page;
    QVBoxLayout *m_layout;
    QTimer *m_render;
    QHash<QString, Reply> m_replies;
    QHash<QString, QToolButton *> m_activities;
};
