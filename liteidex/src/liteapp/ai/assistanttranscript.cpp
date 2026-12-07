#include "assistanttranscript.h"

#include <QAbstractTextDocumentLayout>
#include <QEvent>
#include <QLabel>
#include <QTextBlock>
#include <QScrollBar>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtMath>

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

class MessageView : public QTextBrowser
{
public:
    explicit MessageView(QWidget *parent) : QTextBrowser(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setOpenLinks(false);
        setOpenExternalLinks(false);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        viewport()->setAutoFillBackground(false);
        document()->setDocumentMargin(4);
        connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged,
                this, [this](const QSizeF &size) { setFixedHeight(qCeil(size.height())); });
    }
protected:
    void changeEvent(QEvent *event) override
    {
        QTextBrowser::changeEvent(event);
        if (event->type() == QEvent::FontChange && objectName() == "assistantUserMessage" &&
            document()->blockCount() == 1)
            setMaximumWidth(fontMetrics().horizontalAdvance(toPlainText()) + 26);
    }
    // Rendering a reply must never fetch embedded images or local resources.
    QVariant loadResource(int, const QUrl &) override { return {}; }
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
    auto *scroll = verticalScrollBar();
    connect(scroll, &QScrollBar::rangeChanged, this, [scroll, lastMax = 0](int, int maximum) mutable {
        const bool follow = scroll->value() >= lastMax - 1;
        lastMax = maximum;
        if (follow) scroll->setValue(maximum);
    });
    m_render = new QTimer(this);
    m_render->setSingleShot(true);
    m_render->setInterval(60);
    connect(m_render, &QTimer::timeout, this, &AssistantTranscript::renderPending);
    syncTheme();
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
        "QToolButton#assistantActivity { border: none; text-align: left; color: %3; }"
        "QToolButton#assistantActivity:hover { background: %1; }")
        .arg(blend(background, foreground, 12).name(), foreground.name(), blend(background, foreground, 85).name());
    if (sheet == styleSheet()) return;
    setStyleSheet(sheet);
    for (auto *view : m_page->findChildren<QTextBrowser *>("assistantReply"))
        styleMarkdown(view->document(), colors);
}

void AssistantTranscript::clear()
{
    finishTurn();
    while (auto *item = m_layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
}

QTextBrowser *AssistantTranscript::newTextView()
{
    auto *view = new MessageView(m_page);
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
}

void AssistantTranscript::assistantMessage(const QString &id, const QString &text, bool complete)
{
    auto it = m_replies.find(id);
    if (it == m_replies.end()) {
        auto *view = newTextView();
        view->setObjectName("assistantReply");
        m_layout->addWidget(view);
        it = m_replies.insert(id, {view, {}, false});
    }
    if (complete && !text.isEmpty()) it->text = text;
    else it->text += text;
    it->dirty = true;
    if (complete) renderPending();
    else if (!m_render->isActive()) m_render->start();
}

void AssistantTranscript::renderPending()
{
    for (auto &reply : m_replies) {
        if (!reply.dirty) continue;
        reply.view->document()->setMarkdown(reply.text, QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) | QTextDocument::MarkdownNoHTML);
        auto *document = reply.view->document();
        const auto colors = m_page->palette();
        styleMarkdown(document, colors);
        reply.dirty = false;
    }
}

void AssistantTranscript::activity(const QString &id, const QString &title, const QString &detail)
{
    auto *toggle = m_activities.value(id);
    if (!toggle) {
        auto *row = new QWidget(m_page);
        auto *layout = new QVBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        toggle = new QToolButton(row);
        toggle->setObjectName("assistantActivity");
        toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        toggle->setArrowType(Qt::RightArrow);
        toggle->setAutoRaise(true);
        toggle->setCheckable(true);
        toggle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        layout->addWidget(toggle);
        auto *output = newTextView();
        output->setObjectName("assistantToolOutput");
        layout->addWidget(output);
        output->hide();
        connect(toggle, &QToolButton::toggled, output, [toggle, output](bool open) {
            toggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
            if (open) output->setPlainText(toggle->property("detail").toString());
            output->setVisible(open);
        });
        m_layout->addWidget(row);
        m_activities.insert(id, toggle);
    }
    toggle->setText(QString(title).replace('&', "&&"));
    toggle->setToolTip(title);
    toggle->setProperty("detail", detail);
    if (toggle->isChecked())
        toggle->parentWidget()->findChild<QTextBrowser *>()->setPlainText(detail);
}

void AssistantTranscript::finishTurn()
{
    m_render->stop();
    renderPending();
    m_replies.clear();
    m_activities.clear();
}
