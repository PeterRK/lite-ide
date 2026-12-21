#pragma once

#include <QHash>
#include <QIcon>
#include <QPointer>
#include <QScrollArea>
#include <functional>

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
    void setCanLoadOlderHistory(bool available);
    void prependHistory(const std::function<void()> &render);
    void userMessage(const QString &text, const QList<QPair<QString, QIcon>> &attachments);
    void assistantMessage(const QString &id, const QString &text, bool complete);
    void activity(const QString &id, const QString &title, const QString &detail, bool failed);
    void finishTurn();
signals:
    void linkActivated(const QUrl &url);
    void olderHistoryRequested();
protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
private:
    void syncTheme();
    void clearScrollAnchor();
    void restorePosition(QWidget *anchor, int viewportY);
    bool deferRendering() const;
    bool requestOlderHistoryAtTop();
    struct Reply {
        QTextBrowser *view;
        QString text;
        bool dirty;
    };
    struct Activity {
        QToolButton *toggle;
        int position;
        bool failed;
    };
    void renderPending();
    void setExpanded(QToolButton *button, QWidget *contents, bool open);
    void settleLayout(QWidget *row);
    QTextBrowser *newTextView();
    QWidget *m_page;
    QVBoxLayout *m_layout;
    QTimer *m_render;
    QTimer *m_restoreScroll;
    QHash<QString, Reply> m_replies;
    QHash<QString, Activity> m_activities;
    bool m_toggling = false;
    bool m_finishPending = false;
    bool m_prepending = false;
    bool m_canLoadOlder = false;
    bool m_handlingWheel = false;
    QPointer<QWidget> m_scrollAnchor;
    int m_anchorY = 0;
};
