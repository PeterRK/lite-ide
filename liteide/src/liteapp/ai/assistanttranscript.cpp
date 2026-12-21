#include "assistanttranscript.h"

#include <QAbstractTextDocumentLayout>
#include <QCoreApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QScopedValueRollback>
#include <QTextBlock>
#include <QScrollBar>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>
#include <algorithm>
#include <utility>

namespace {
QColor blend(const QColor &background, const QColor &foreground, int percent)
{
    const auto channel = [percent](int a, int b) { return (a*(100-percent) + b*percent)/100; };
    return QColor(channel(background.red(), foreground.red()), channel(background.green(), foreground.green()),
                  channel(background.blue(), foreground.blue()));
}

void styleMarkdown(QTextDocument *document, const QPalette &colors)
{
    const auto bg = colors.color(QPalette::Window);
    const auto fg = colors.color(QPalette::WindowText);
    const auto link = bg.lightness() < 128 ? QColor("#77bdfb") : QColor("#075b9c");
    QTextCursor cursor(document);
    cursor.beginEditBlock();
    for (auto block = document->begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const auto format = fragment.charFormat();
            QTextCharFormat highlight;
            if (format.isAnchor()) highlight.setForeground(link);
            else if (format.fontFixedPitch()) highlight.setBackground(blend(bg, fg, 12));
            else continue;
            cursor.setPosition(fragment.position());
            cursor.setPosition(fragment.position()+fragment.length(), QTextCursor::KeepAnchor);
            cursor.mergeCharFormat(highlight);
        }
    }
    cursor.endEditBlock();
}

QToolButton *disclosureButton(QWidget *parent, const QString &name)
{
    auto *button = new QToolButton(parent);
    button->setObjectName(name);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setArrowType(Qt::RightArrow);
    button->setAutoRaise(true);
    button->setCheckable(true);
    button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    QObject::connect(button, &QToolButton::toggled, button, [button](bool open) {
        button->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    });
    return button;
}

class MessageView : public QTextBrowser
{
public:
    MessageView(QWidget *parent, QWidget *scrollViewport)
        : QTextBrowser(parent), m_scrollViewport(scrollViewport)
    {
        setFrameShape(QFrame::NoFrame);
        setOpenLinks(false);
        setOpenExternalLinks(false);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        viewport()->setAutoFillBackground(false);
        document()->setDocumentMargin(4);
        connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, [this] {
            // Notify nested tool rows and the page together, before the next paint.
            for (QWidget *w = this; w && w->parentWidget() != m_scrollViewport; w = w->parentWidget()) {
                if (w->isHidden()) break;
                w->updateGeometry();
            }
        });
    }

    // A long document can report partial heights while laying out its blocks.
    // Query the full height when the parent layout actually needs it.
    QSize sizeHint() const override { return QSize(0, qCeil(document()->size().height())); }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void wheelEvent(QWheelEvent *event) override
    {
        if (event->modifiers().testFlag(Qt::ControlModifier)) {
            QTextBrowser::wheelEvent(event);
            return;
        }
        // Message documents are sized to their contents, so the transcript owns scrolling.
        const auto global = event->globalPosition();
        QWheelEvent scroll(m_scrollViewport->mapFromGlobal(global), global, event->pixelDelta(),
                           event->angleDelta(), event->buttons(), event->modifiers(), event->phase(),
                           event->inverted(), event->source(), event->pointingDevice());
        QCoreApplication::sendEvent(m_scrollViewport, &scroll);
        event->accept();
    }

    void changeEvent(QEvent *event) override
    {
        QTextBrowser::changeEvent(event);
        if (event->type() == QEvent::FontChange && objectName() == "assistantUserMessage" &&
            document()->blockCount() == 1)
            setMaximumWidth(fontMetrics().horizontalAdvance(toPlainText()) + 26);
    }
    // Rendering a reply must never fetch embedded images or local resources.
    QVariant loadResource(int, const QUrl &) override { return {}; }
private:
    QWidget *m_scrollViewport;
};
}

AssistantTranscript::AssistantTranscript(QWidget *parent) : QScrollArea(parent), m_page(new QWidget)
{
    setObjectName("assistantHistory");
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_page->setObjectName("assistantTranscriptPage");
    m_layout = new QVBoxLayout(m_page);
    m_layout->setAlignment(Qt::AlignTop);
    m_layout->setContentsMargins(6, 6, 6, 6);
    m_layout->setSpacing(8);
    setWidget(m_page);
    m_restoreScroll = new QTimer(this);
    m_restoreScroll->setSingleShot(true);
    auto *scroll = verticalScrollBar();
    connect(m_restoreScroll, &QTimer::timeout, this, [this] {
        restorePosition(m_scrollAnchor, m_anchorY);
        m_prepending = false;
    });
    connect(scroll, &QScrollBar::rangeChanged, this, [this, scroll, lastMax = 0](int, int maximum) mutable {
        const bool follow = scroll->value() >= lastMax - 1;
        lastMax = maximum;
        if (scroll->isSliderDown() || m_toggling) return;
        if (m_scrollAnchor) m_restoreScroll->start(0);
        else if (follow && !m_prepending) scroll->setValue(maximum);
    });
    connect(scroll, &QScrollBar::actionTriggered, this, [this](int action) {
        if (m_handlingWheel) return;
        clearScrollAnchor();
        if (action == QAbstractSlider::SliderSingleStepSub || action == QAbstractSlider::SliderPageStepSub ||
            action == QAbstractSlider::SliderToMinimum)
            QTimer::singleShot(0, this, [this] { requestOlderHistoryAtTop(); });
    });
    m_render = new QTimer(this);
    m_render->setSingleShot(true);
    m_render->setInterval(60);
    connect(m_render, &QTimer::timeout, this, &AssistantTranscript::renderPending);
    connect(scroll, &QScrollBar::sliderPressed, this, [this] {
        clearScrollAnchor();
        m_render->stop();
    });
    connect(scroll, &QScrollBar::sliderReleased, this, [this] {
        if (std::exchange(m_finishPending, false)) finishTurn();
        else renderPending();
        requestOlderHistoryAtTop();
    });
    syncTheme();
}

bool AssistantTranscript::eventFilter(QObject *watched, QEvent *event)
{
    // Qt coalesces page layout requests. Sync the scrollbar in the same event
    // so the next frame cannot paint new rows with the previous scroll range.
    if (watched == m_page && event->type() == QEvent::LayoutRequest && isVisible())
        settleLayout(m_page);
    if (watched == m_scrollAnchor && event->type() == QEvent::Move)
        m_restoreScroll->start(0);
    return QScrollArea::eventFilter(watched, event);
}

void AssistantTranscript::clearScrollAnchor()
{
    if (m_scrollAnchor) m_scrollAnchor->removeEventFilter(this);
    m_scrollAnchor.clear();
}

void AssistantTranscript::restorePosition(QWidget *anchor, int viewportY)
{
    auto *scroll = verticalScrollBar();
    if (!anchor || scroll->isSliderDown()) return;
    scroll->setValue(anchor->mapTo(m_page, QPoint()).y() - viewportY);
}

void AssistantTranscript::wheelEvent(QWheelEvent *event)
{
    clearScrollAnchor();
    // Qt also emits scrollbar actions for wheel events. Use only the wheel delta for those.
    const QScopedValueRollback wheel(m_handlingWheel, true);
    QScrollArea::wheelEvent(event);
    const int dy = event->pixelDelta().isNull() ? event->angleDelta().y() : event->pixelDelta().y();
    if (dy > 0 && !event->modifiers().testFlag(Qt::ControlModifier) && requestOlderHistoryAtTop())
        event->accept();
}

void AssistantTranscript::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Up || event->key() == Qt::Key_PageUp || event->key() == Qt::Key_Home) {
        clearScrollAnchor();
        if (requestOlderHistoryAtTop()) {
            event->accept();
            return;
        }
    }
    QScrollArea::keyPressEvent(event);
}

bool AssistantTranscript::requestOlderHistoryAtTop()
{
    const auto *scroll = verticalScrollBar();
    if (!m_canLoadOlder || m_prepending || scroll->isSliderDown() || scroll->value() != scroll->minimum()) return false;
    emit olderHistoryRequested();
    return true;
}

void AssistantTranscript::changeEvent(QEvent *event)
{
    QScrollArea::changeEvent(event);
    if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)
        QTimer::singleShot(0, this, &AssistantTranscript::syncTheme);
}

void AssistantTranscript::syncTheme()
{
    const auto colors = parentWidget() ? parentWidget()->palette() : palette();
    const QColor background = colors.color(QPalette::Window);
    const QColor foreground = colors.color(QPalette::WindowText);
    const QString sheet = QStringLiteral(
        "QScrollArea#assistantHistory, QTextBrowser#assistantReply, QTextBrowser#assistantToolOutput {"
        "border: none; background: transparent; padding: 0; }"
        "QTextBrowser#assistantUserMessage { border: none; border-radius: 8px; padding: 0; background: %1; color: %2; }"
        "QToolButton#assistantActivity, QToolButton#assistantActivityGroup { border: none; text-align: left; color: %3; }"
        "QToolButton#assistantActivity:hover, QToolButton#assistantActivityGroup:hover { background: %1; }")
        .arg(blend(background, foreground, 12).name(), foreground.name(), blend(background, foreground, 85).name());
    if (sheet == styleSheet()) return;
    setStyleSheet(sheet);
    for (auto *view : m_page->findChildren<QTextBrowser *>("assistantReply"))
        styleMarkdown(view->document(), colors);
}

void AssistantTranscript::clear()
{
    m_restoreScroll->stop();
    clearScrollAnchor();
    m_finishPending = false;
    m_prepending = false;
    setCanLoadOlderHistory(false);
    m_render->stop();
    m_replies.clear();
    m_activities.clear();
    while (auto *item = m_layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
}

void AssistantTranscript::setCanLoadOlderHistory(bool available)
{
    m_canLoadOlder = available;
}

void AssistantTranscript::prependHistory(const std::function<void()> &render)
{
    clearScrollAnchor();
    auto *firstItem = m_layout->itemAt(0);
    m_scrollAnchor = firstItem ? firstItem->widget() : nullptr;
    if (m_scrollAnchor) {
        m_anchorY = m_scrollAnchor->mapTo(viewport(), QPoint()).y();
        m_scrollAnchor->installEventFilter(this);
    }
    m_prepending = true;

    // Use separate item indexes so paging does not replace the views for a live turn.
    auto *page = new QWidget(m_page);
    auto *olderLayout = new QVBoxLayout(page);
    olderLayout->setContentsMargins(0, 0, 0, 0);
    olderLayout->setSpacing(m_layout->spacing());
    auto *currentLayout = std::exchange(m_layout, olderLayout);
    auto replies = std::exchange(m_replies, {});
    auto activities = std::exchange(m_activities, {});
    render();
    finishTurn();
    m_replies = std::move(replies);
    m_activities = std::move(activities);
    m_layout = currentLayout;
    if (olderLayout->count()) {
        m_layout->insertWidget(0, page);
        page->show();
        settleLayout(page);
        restorePosition(m_scrollAnchor, m_anchorY);
    } else {
        delete page;
    }
    if (!verticalScrollBar()->isSliderDown() &&
        std::any_of(m_replies.cbegin(), m_replies.cend(), [](const Reply &reply) { return reply.dirty; }))
        m_render->start();

    m_restoreScroll->start(0);
}

QTextBrowser *AssistantTranscript::newTextView()
{
    auto *view = new MessageView(m_page, viewport());
    connect(view, &QTextBrowser::anchorClicked, this, &AssistantTranscript::linkActivated);
    return view;
}

void AssistantTranscript::userMessage(const QString &text, const QList<QPair<QString, QIcon>> &attachments)
{
    for (const auto &attachment : attachments) {
        auto *thumb = new QLabel(m_page);
        if (attachment.second.isNull()) {
            thumb->setObjectName("assistantSentFile");
            thumb->setTextFormat(Qt::PlainText);
            thumb->setText(attachment.first);
        } else {
            thumb->setObjectName("assistantSentImage");
            thumb->setPixmap(attachment.second.pixmap(QSize(64, 64)));
        }
        thumb->setAccessibleName(attachment.first);
        thumb->setToolTip(attachment.first);
        m_layout->addWidget(thumb, 0, Qt::AlignRight);
        thumb->show();
    }
    if (text.isEmpty()) return;
    auto *row = new QWidget(m_page);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 4, 0, 4);
    layout->addStretch(1);
    auto *view = newTextView();
    view->setObjectName("assistantUserMessage");
    view->document()->setDocumentMargin(8);
    view->setPlainText(text);
    view->ensurePolished();
    view->setMaximumWidth(qCeil(view->fontMetrics().horizontalAdvance(text.section('\n', 0, 0)) + 26.0));
    if (text.contains('\n')) view->setMaximumWidth(QWIDGETSIZE_MAX);
    layout->addWidget(view, 5);
    m_layout->addWidget(row);
    row->show();
}

bool AssistantTranscript::deferRendering() const
{
    // Older pages use a separate layout and must be sized before restoring the anchor.
    return verticalScrollBar()->isSliderDown() && m_layout == m_page->layout();
}

void AssistantTranscript::assistantMessage(const QString &id, const QString &text, bool complete)
{
    auto it = m_replies.find(id);
    if (it == m_replies.end()) {
        if (text.isEmpty()) return;
        auto *view = newTextView();
        view->setObjectName("assistantReply");
        // Reserve the message's place without giving an empty browser a temporary height.
        view->hide();
        m_layout->addWidget(view);
        it = m_replies.insert(id, {view, {}, false});
    }
    if (!text.isEmpty() && (!complete || it->text != text)) {
        if (complete) it->text = text;
        else it->text += text;
        it->dirty = true;
    }
    if (deferRendering()) return;
    if (complete) renderPending();
    else if (!m_render->isActive()) m_render->start();
}

void AssistantTranscript::renderPending()
{
    for (auto &reply : m_replies) {
        if (!reply.dirty) continue;
        auto *document = reply.view->document();
        // Apply Markdown and theme colors in a single layout pass.
        document->setLayoutEnabled(false);
        document->setMarkdown(reply.text, QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) | QTextDocument::MarkdownNoHTML);
        styleMarkdown(document, m_page->palette());
        document->setLayoutEnabled(true);
        reply.view->show();
        reply.dirty = false;
    }
}

void AssistantTranscript::activity(const QString &id, const QString &title, const QString &detail, bool failed)
{
    auto it = m_activities.find(id);
    if (it == m_activities.end()) {
        auto *row = new QWidget(m_page);
        auto *layout = new QVBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto *toggle = disclosureButton(row, "assistantActivity");
        layout->addWidget(toggle);
        connect(toggle, &QToolButton::toggled, row, [this, toggle, layout, output = static_cast<QTextBrowser *>(nullptr)](bool open) mutable {
            if (open && !output) {
                output = newTextView();
                output->setObjectName("assistantToolOutput");
                layout->addWidget(output);
            }
            if (open) output->setPlainText(toggle->property("detail").toString());
            if (output) setExpanded(toggle, output, open);
        });
        it = m_activities.insert(id, {toggle, m_layout->count(), failed});
        m_layout->addWidget(row);
    }
    it->failed = failed;
    auto *toggle = it->toggle;
    toggle->setText(QString(title).replace('&', "&&"));
    toggle->setToolTip(title);
    toggle->setProperty("detail", detail);
    if (toggle->isChecked())
        toggle->parentWidget()->findChild<QTextBrowser *>()->setPlainText(detail);
}

void AssistantTranscript::finishTurn()
{
    if (deferRendering()) {
        m_finishPending = true;
        return;
    }
    m_render->stop();
    renderPending();
    m_replies.clear();
    if (m_activities.isEmpty()) return;

    auto activities = m_activities.values();
    m_activities.clear();
    std::sort(activities.begin(), activities.end(), [](const Activity &left, const Activity &right) {
        return left.position < right.position;
    });
    const int position = m_layout->indexOf(activities.front().toggle->parentWidget());
    auto *group = new QWidget(m_page);
    auto *layout = new QVBoxLayout(group);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *summary = disclosureButton(group, "assistantActivityGroup");
    layout->addWidget(summary);
    auto *details = new QWidget(group);
    details->hide();
    auto *rows = new QVBoxLayout(details);
    rows->setContentsMargins(12, 0, 0, 0);
    rows->setSpacing(0);
    layout->addWidget(details);

    int failed = 0;
    for (const auto &activity : activities) {
        auto *row = activity.toggle->parentWidget();
        if (row == m_scrollAnchor) {
            clearScrollAnchor();
            m_scrollAnchor = group;
            group->installEventFilter(this);
        }
        m_layout->removeWidget(row);
        rows->addWidget(row);
        failed += activity.failed;
    }
    const auto title = failed ? tr("Tool calls (%1, %2 failed)").arg(activities.size()).arg(failed)
                              : tr("Tool calls (%1)").arg(activities.size());
    summary->setText(title);
    summary->setToolTip(title);
    connect(summary, &QToolButton::toggled, details, [this, summary, details](bool open) {
        setExpanded(summary, details, open);
    });
    m_layout->insertWidget(position, group);
    group->show();
}

void AssistantTranscript::setExpanded(QToolButton *button, QWidget *contents, bool open)
{
    // A manual disclosure should keep the clicked button in place even at the bottom.
    clearScrollAnchor();
    const QScopedValueRollback toggling(m_toggling, true);
    const int y = button->mapTo(viewport(), QPoint()).y();
    contents->setVisible(open);
    settleLayout(button->parentWidget());
    restorePosition(button, y);
}

void AssistantTranscript::settleLayout(QWidget *row)
{
    // Only the changed branch needs to propagate its new size to the scroll area.
    const int width = m_page->width();
    QEvent request(QEvent::LayoutRequest);
    for (int pass = 0; pass < 2; ++pass) {
        for (auto *widget = row; widget && widget != viewport(); widget = widget->parentWidget()) {
            if (auto *layout = widget->layout()) layout->activate();
        }
        QCoreApplication::sendEvent(this, &request);
        // A scrollbar appearing or disappearing can change the text wrapping.
        if (width == m_page->width()) break;
    }
}
