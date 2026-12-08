#include "assistantmodelpicker.h"

#include <QComboBox>
#include <QFrame>
#include <QBoxLayout>
#include <QLabel>
#include <QScreen>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyleOptionToolButton>
#include <QStylePainter>

namespace {
const QString lightning = QStringLiteral("⚡︎");

QString fastTier(const QJsonObject &model)
{
    for (const auto &tier : model.value("serviceTiers").toArray()) {
        const auto id = tier.toObject().value("id").toString();
        if (id == "priority" || id == "fast") return id;
    }
    const auto extra = model.value("additionalSpeedTiers").toArray();
    if (extra.contains("fast")) return QStringLiteral("fast");
    if (extra.contains("priority")) return QStringLiteral("priority");
    return {};
}
}

AssistantModelPicker::AssistantModelPicker(QWidget *parent) : QToolButton(parent)
{
    setObjectName("assistantModelPicker");
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    setStyleSheet("QToolButton#assistantModelPicker { border: none; border-radius: 6px; margin: 0; padding: 0 7px;"
                  "background: rgba(128,128,128,32); }"
                  "QToolButton#assistantModelPicker:hover, QToolButton#assistantModelPicker:focus {"
                  "background: rgba(128,128,128,64); }");
    m_popup = new QFrame(this, Qt::Popup);
    m_popup->setObjectName("assistantModelPopup");
    m_popup->setStyleSheet("QFrame#assistantModelPopup { border: 1px solid rgba(128,128,128,165); border-radius: 6px; }");
    m_popup->setAttribute(Qt::WA_NoMouseReplay);
    auto *layout = new QVBoxLayout(m_popup);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(6);
    auto *modelRow = new QHBoxLayout;
    modelRow->setSpacing(8);
    layout->addLayout(modelRow);
    m_models = new QComboBox;
    m_models->setObjectName("assistantModel");
    m_models->setAccessibleName(tr("Model"));
    m_models->setStyleSheet("QComboBox#assistantModel::down-arrow { image: url(:/images/listpage.png);"
                           "width: 9px; height: 9px; border: none; background: transparent; }");
    m_models->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    modelRow->addWidget(m_models, 1);
    m_fast = new QToolButton;
    m_fast->setObjectName("assistantSpeed");
    m_fast->setText(lightning);
    m_fast->setAccessibleName(tr("Fast"));
    m_fast->setToolTip(tr("Fast"));
    m_fast->setCheckable(true);
    m_fast->setAutoRaise(true);
    m_fast->setStyleSheet("QToolButton:checked { background: palette(highlight); color: palette(highlighted-text); }");
    modelRow->addWidget(m_fast);

    m_effortRow = new QWidget;
    auto *effortRow = new QHBoxLayout(m_effortRow);
    effortRow->setContentsMargins(0, 0, 0, 0);
    effortRow->setSpacing(8);
    layout->addWidget(m_effortRow);
    auto *caption = new QLabel(tr("Reasoning effort"));
    effortRow->addWidget(caption);
    m_slider = new QSlider(Qt::Horizontal);
    m_slider->setObjectName("assistantEffort");
    m_slider->setAccessibleName(tr("Reasoning effort"));
    caption->setBuddy(m_slider);
    m_slider->setPageStep(1);
    m_slider->setStyleSheet("QSlider { border: none; background: transparent; }"
                            "QSlider::groove:horizontal { height: 6px; border-radius: 3px;"
                            "background: rgba(128,128,128,95); }"
                            "QSlider::sub-page:horizontal { background: palette(highlight); border-radius: 3px; }"
                            "QSlider::handle:horizontal { width: 12px; margin: -4px 0; border-radius: 7px;"
                            "background: #f4f4f4; border: 1px solid palette(highlight); }"
                            "QSlider::handle:horizontal:focus { border: 2px solid palette(highlight); }");
    m_slider->setMinimumHeight(qMax(24, fontMetrics().height() + 6));
    m_slider->setMinimumWidth(fontMetrics().averageCharWidth() * 9);
    effortRow->addWidget(m_slider, 1);
    m_levelName = new QLabel;
    m_levelName->setObjectName("assistantEffortLevel");
    m_levelName->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_levelName->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Preferred);
    m_levelName->setTextFormat(Qt::PlainText);
    effortRow->addWidget(m_levelName);

    connect(this, &QToolButton::clicked, this, [this] {
        positionPopup();
        m_popup->show();
        m_models->setFocus(Qt::PopupFocusReason);
    });
    auto *dismiss = new QShortcut(QKeySequence(Qt::Key_Escape), m_popup);
    dismiss->setContext(Qt::WidgetWithChildrenShortcut);
    connect(dismiss, &QShortcut::activated, m_popup, &QWidget::hide);
    connect(m_slider, &QSlider::valueChanged, this, [this] {
        m_savedEfforts.insert(m_models->currentData().toString(), effort());
        refreshSummary();
    });
    connect(m_fast, &QToolButton::clicked, this, [this] {
        m_speedChanged = true;
        refreshSummary();
    });
    reset();
}

void AssistantModelPicker::reset()
{
    m_popup->hide();
    m_savedEfforts.clear();
    m_models->clear();
    configure({}, {}, false, {});
}

void AssistantModelPicker::setNextTurn(bool nextTurn)
{
    if (m_nextTurn == nextTurn) return;
    m_nextTurn = nextTurn;
    refreshSummary();
}

void AssistantModelPicker::configure(const QJsonObject &model, const QString &configuredEffort,
                                     bool allowFast, const QString &configuredSpeed)
{
    const QString preferred = m_savedEfforts.value(m_models->currentData().toString(), configuredEffort);
    const auto defaultEffort = model.value("defaultReasoningEffort").toString();
    m_levels = {};
    int levelWidth = 0;
    int selected = -1;
    int fallback = 0;
    for (const auto &option : model.value("supportedReasoningEfforts").toArray()) {
        const auto id = option.toObject().value("reasoningEffort").toString();
        if (id.isEmpty()) continue;
        if (id == preferred) selected = m_levels.size();
        if (id == defaultEffort) fallback = m_levels.size();
        levelWidth = qMax(levelWidth, m_levelName->fontMetrics().horizontalAdvance(effortLabel(id)));
        m_levels.append(option);
    }
    {
        const QSignalBlocker block(m_slider);
        m_slider->setRange(0, qMax(0, int(m_levels.size()) - 1));
        m_slider->setValue(selected >= 0 ? selected : fallback);
    }
    m_slider->setVisible(m_levels.size() > 1);
    m_levelName->setMinimumWidth(levelWidth);
    m_effortRow->setVisible(!m_levels.isEmpty());
    m_fastTier = allowFast ? fastTier(model) : QString();
    const auto tier = configuredSpeed.isEmpty() ? model.value("defaultServiceTier").toString() : configuredSpeed;
    m_fast->setVisible(!m_fastTier.isEmpty());
    m_fast->setChecked(!m_fastTier.isEmpty() && (tier == "fast" || tier == "priority"));
    m_speedChanged = false;
    refreshSummary();
    if (m_popup->isVisible()) positionPopup();
}

QString AssistantModelPicker::effort() const
{
    return m_levels.isEmpty() ? QString() : m_levels.at(m_slider->value()).toObject().value("reasoningEffort").toString();
}

QString AssistantModelPicker::speedOverride() const
{
    if (!m_speedChanged || m_fastTier.isEmpty()) return {};
    return m_fast->isChecked() ? m_fastTier : QStringLiteral("default");
}

QString AssistantModelPicker::effortLabel(const QString &id)
{
    const QHash<QString, QString> labels{
        {"none", tr("Off")}, {"minimal", tr("Minimal")}, {"low", tr("Low")}, {"medium", tr("Medium")},
        {"high", tr("High")}, {"xhigh", tr("Extra high")}, {"max", tr("Maximum")}
    };
    return labels.value(id, id);
}

void AssistantModelPicker::refreshSummary()
{
    const auto level = effortLabel(effort());
    m_levelName->setText(level);
    m_slider->setAccessibleDescription(level);
    m_slider->setToolTip(m_levels.isEmpty() ? QString() : m_levels.at(m_slider->value()).toObject().value("description").toString(level));
    QStringList summary;
    if (m_fast->isChecked()) summary << lightning;
    summary << (m_models->currentText().isEmpty() ? tr("Model") : m_models->currentText());
    if (!level.isEmpty()) summary << level;
    setText(summary.join(' '));
    QStringList details{tr("Model") + " · " + m_models->currentText()};
    if (!level.isEmpty()) details << tr("Reasoning effort") + " · " + level;
    if (!m_fastTier.isEmpty()) details << tr("Speed") + " · " + (m_fast->isChecked() ? tr("Fast") : tr("Standard"));
    setAccessibleName(details.join(", "));
    const QString nextTurnHint = m_nextTurn ? tr("Changes apply to the next turn.") : QString();
    setAccessibleDescription(nextTurnHint);
    if (!nextTurnHint.isEmpty()) details << nextTurnHint;
    setToolTip(details.join('\n'));
}

void AssistantModelPicker::positionPopup()
{
    const auto bounds = screen()->availableGeometry();
    m_popup->layout()->activate();
    const auto hint = m_popup->sizeHint();
    // Leave more space between slider positions when the model offers more effort levels.
    const int extraChars = qBound(0, int(m_levels.size()) - 3, 3);
    const int preferredWidth = fontMetrics().averageCharWidth() * (33 + extraChars);
    m_popup->resize(qMin(bounds.width(), qMax(hint.width(), preferredWidth)), hint.height());
    const auto anchor = mapToGlobal(QPoint(width(), 0));
    const int x = qBound(bounds.left(), anchor.x() - m_popup->width(), bounds.right() + 1 - m_popup->width());
    const int above = anchor.y() - m_popup->height() - 4;
    const int y = above >= bounds.top() ? above : anchor.y() + height() + 4;
    m_popup->move(x, qBound(bounds.top(), y, bounds.bottom() + 1 - m_popup->height()));
}

QSize AssistantModelPicker::minimumSizeHint() const
{
    return {fontMetrics().horizontalAdvance(QStringLiteral("…")) + 18, sizeHint().height()};
}

void AssistantModelPicker::paintEvent(QPaintEvent *)
{
    QStyleOptionToolButton option;
    initStyleOption(&option);
    option.text = fontMetrics().elidedText(option.text, Qt::ElideMiddle, qMax(0, width() - 14));
    QStylePainter painter(this);
    painter.drawComplexControl(QStyle::CC_ToolButton, option);
}

void AssistantModelPicker::hideEvent(QHideEvent *event)
{
    m_popup->hide();
    QToolButton::hideEvent(event);
}
