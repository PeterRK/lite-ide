#include "assistantpanel.h"
#include "assistantmodelpicker.h"
#include "assistantsettings.h"
#include "assistantattachments.h"
#include "assistanttranscript.h"
#include "keystore.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QStyledItemDelegate>
#include <QRegularExpression>
#include <QScreen>
#include <QSignalBlocker>
#include <QTextCursor>
#include <QTextDocumentFragment>
#include <QStyle>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <memory>
#include <utility>

namespace {
class CompactSelector : public QComboBox
{
public:
    CompactSelector()
    {
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        // The platform menu delegate reserves space for check marks and shortcuts.
        setItemDelegate(new QStyledItemDelegate(this));
        view()->setStyleSheet("QAbstractItemView { padding: 0; margin: 0; }"
                              "QAbstractItemView::item { padding: 1px 3px; margin: 0; }");
        connect(this, &QComboBox::currentTextChanged, this, [this] { updateGeometry(); });
    }

    QSize sizeHint() const override
    {
        QStyleOptionComboBox option;
        initStyleOption(&option);
        // Measure the label area separately from the frame and the drop-down arrow.
        option.rect.setWidth(200);
        const QRect field = style()->subControlRect(QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxEditField, this);
        const auto label = currentIndex() < 0 ? itemText(0) : currentText();
        return {fontMetrics().horizontalAdvance(label) + option.rect.width() - field.width() + 2,
                QComboBox::sizeHint().height()};
    }

    QSize minimumSizeHint() const override { return sizeHint(); }

    void showPopup() override
    {
        view()->setMinimumWidth(view()->sizeHintForColumn(0) + 2 * view()->frameWidth());
        QComboBox::showPopup();
    }
};

class HeaderButton : public QToolButton
{
public:
    enum Symbol { History, Settings, Compose };
    HeaderButton(Symbol symbol, const QString &label) : symbol(symbol)
    {
        setAccessibleName(label);
        setToolTip(label);
        setFocusPolicy(Qt::StrongFocus);
        setAutoRaise(true);
        const int side = qMax(24, fontMetrics().height() + 10);
        setFixedSize(side, side);
        setStyleSheet("QToolButton { border: none; border-radius: 4px; background: transparent; }"
                      "QToolButton:hover, QToolButton:checked, QToolButton:focus { background: rgba(128,128,128,45); }");
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QStyleOptionToolButton option;
        initStyleOption(&option);
        QStylePainter painter(this);
        painter.drawComplexControl(QStyle::CC_ToolButton, option);
        const auto side = qMin(width(), height()) - 7;
        painter.translate((width()-side)/2.0, (height()-side)/2.0);
        painter.scale(side/20.0, side/20.0);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(option.palette.color(QPalette::ButtonText), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        switch (symbol) {
        case History:
            painter.drawArc(QRectF(3, 3, 14, 14), 146*16, -313*16);
            painter.drawPolyline(QPolygonF{{2,3}, {2,7}, {6,7}});
            painter.drawPolyline(QPolygonF{{10,6}, {10,10}, {13,12}});
            break;
        case Settings:
            painter.drawLines(QList<QLineF>{{3,6,6,6}, {10,6,17,6}, {3,14,11,14}, {15,14,17,14}});
            painter.drawEllipse(QPointF(8,6), 2, 2);
            painter.drawEllipse(QPointF(13,14), 2, 2);
            break;
        case Compose:
            painter.drawPolyline(QPolygonF{{8,4}, {3,4}, {3,17}, {16,17}, {16,12}});
            painter.drawPolygon(QPolygonF{{8,12}, {9,9}, {15,3}, {17,5}, {11,11}});
            break;
        }
    }
private:
    Symbol symbol;
};

QString tomlString(const QString &value)
{
    // A JSON-quoted path also escapes quotes and backslashes in TOML basic strings.
    const auto encoded = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(encoded.mid(1, encoded.size()-2));
}

QString approvalPreview(const QString &text)
{
    // Bound both multiline scripts and single commands with long arguments.
    if (text.size() <= 600 && text.count('\n') < 10) return text;
    auto head = text.left(400).section('\n', 0, 5);
    auto tail = text.right(160).section('\n', -3);
    if (!head.isEmpty() && head.back().isHighSurrogate()) head.chop(1);
    if (!tail.isEmpty() && tail.front().isLowSurrogate()) tail.remove(0, 1);
    return head + QStringLiteral("\n…\n") + tail;
}
}

QSize AssistantPanel::sizeHint() const
{
    auto size = QWidget::sizeHint();
    size.setWidth(qMin(size.width(), fontMetrics().height() * 22));
    return size;
}

AssistantPanel::AssistantPanel(AssistantSettings *settings, QWidget *parent)
    : QWidget(parent), m_settings(settings), m_client(this)
{
    setObjectName("assistantPanel");
    auto *layout = new QVBoxLayout(this);
    auto *top = new QHBoxLayout;
    layout->addLayout(top);
    m_connection = new CompactSelector;
    m_connection->setObjectName("assistantConnection");
    m_connection->addItem(QStringLiteral("ChatGPT"), "chatgpt");
    m_connection->addItem(QStringLiteral("DeepSeek"), "deepseek");
    m_providerOverride = settings->providerOverride();
    m_connection->setCurrentIndex(m_connection->findData(m_providerOverride));
    buildProjectPicker(top);
    top->addWidget(m_connection);
    const QString selectorStyle = QStringLiteral(
        "QComboBox { background: transparent; border: none; border-radius: 4px; padding: 2px 14px 2px 4px; }"
        "QComboBox:hover, QComboBox:focus { background: rgba(128,128,128,40); }"
        "QComboBox::drop-down { border: none; width: 14px; }"
        "QComboBox::down-arrow { image: url(:/images/listpage.png); width: 8px; height: 8px; border: none; background: transparent; }");
    m_project->setStyleSheet(selectorStyle);
    const QString compactStyle = selectorStyle + QStringLiteral(
        "QComboBox { combobox-popup: 0; margin: 0; padding: 0 2px 0 4px; }"
        "QComboBox::drop-down { width: 12px; }");
    m_connection->setStyleSheet(compactStyle);
    m_recent = new HeaderButton(HeaderButton::History, tr("Recent chats"));
    m_recent->setObjectName("assistantRecent");
    m_recent->setCheckable(true);
    top->addWidget(m_recent);
    auto *options = new HeaderButton(HeaderButton::Settings, tr("AI Assistant settings"));
    top->addWidget(options);
    m_new = new HeaderButton(HeaderButton::Compose, tr("New chat"));
    m_new->setObjectName("assistantNewChat");
    top->addWidget(m_new);
    connect(options, &QToolButton::clicked, this, [this] { m_settings->app->optionManager()->exec("option/assistant"); });
    m_status = new QLabel;
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_status);
    auto *actions = new QHBoxLayout;
    layout->addLayout(actions);
    m_connect = new QPushButton(tr("Connect"));
    m_login = new QPushButton(tr("Sign in with ChatGPT"));
    m_diff = new QPushButton(tr("View changes"));
    actions->addWidget(m_connect);
    actions->addWidget(m_login);
    actions->addWidget(m_diff);
    actions->addStretch();
    buildSessionList(layout);
    m_history = new AssistantTranscript;
    connect(m_history, &AssistantTranscript::olderHistoryRequested, this, &AssistantPanel::loadOlderTurns);
    connect(m_history, &AssistantTranscript::linkActivated, this, &AssistantPanel::openLink);
    layout->addWidget(m_history, 1);

    auto *composer = new QFrame;
    composer->setObjectName("assistantComposer");
    const int controlHeight = qMax(24, fontMetrics().height() + 6);
    composer->setStyleSheet(QStringLiteral(
        "QFrame#assistantComposer { border: 1px solid palette(mid); border-radius: 8px; }"
        "#assistantAttachButton, #assistantSend, #assistantStop {"
        " min-width: %2px; max-width: %2px; min-height: %2px; max-height: %2px;"
        " margin: 0; padding: 0; border: 1px solid transparent; border-radius: %1px;"
        " background: #22669b; color: white; font-weight: bold; }"
        "#assistantAttachButton:hover, #assistantSend:hover, #assistantStop:hover { background: #297bb8; }"
        "#assistantAttachButton:pressed, #assistantSend:pressed, #assistantStop:pressed { background: #19527d; }"
        "#assistantAttachButton:focus, #assistantSend:focus, #assistantStop:focus { border: 1px solid palette(highlighted-text); }"
        "#assistantAttachButton:disabled, #assistantSend:disabled, #assistantStop:disabled { background: #586474; color: #eeeeee; }")
        .arg(controlHeight / 2).arg(controlHeight - 2));
    auto *inputLayout = new QVBoxLayout(composer);
    inputLayout->setContentsMargins(6, 4, 6, 4);
    layout->addWidget(composer);
    m_attachmentRow = new QWidget;
    auto *attachments = new QHBoxLayout(m_attachmentRow);
    attachments->setContentsMargins(0, 0, 0, 0);
    m_attachments = new AssistantAttachments;
    attachments->addWidget(m_attachments, 1);
    auto *remove = new QToolButton;
    remove->setObjectName("assistantRemoveAttachment");
    remove->setText(QStringLiteral("×"));
    remove->setToolTip(tr("Remove selected attachment"));
    remove->setAccessibleName(remove->toolTip());
    attachments->addWidget(remove);
    connect(remove, &QToolButton::clicked, this, [this] {
        delete m_attachments->takeItem(m_attachments->currentRow());
        updateControls();
    });
    inputLayout->addWidget(m_attachmentRow);
    auto *promptEdit = new AssistantPrompt;
    m_prompt = promptEdit;
    connect(promptEdit, &AssistantPrompt::imagePasted, this, [this](const QImage &image) {
        if (m_conversation.state() != AssistantConversation::Ready) return;
        if (!m_supportsImages) { showError(tr("Choose a model that supports images.")); return; }
        if (!m_attachments->addScreenshot(image, tr("Screenshot"))) showError(tr("Could not read image."));
        updateControls();
    });
    m_prompt->setPlaceholderText(tr("Ask about this project…"));
    m_prompt->setObjectName("assistantPrompt");
    m_prompt->setFrameShape(QFrame::NoFrame);
    m_prompt->setStyleSheet("QPlainTextEdit#assistantPrompt { border: none; background: transparent; }");
    m_prompt->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_prompt, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        std::unique_ptr<QMenu> menu(m_prompt->createStandardContextMenu(pos));
        auto *editor = m_settings->app->editorManager()->currentEditor();
        if (auto *text = LiteApi::getTextEditor(editor)) {
            const auto cursor = text->textCursor();
            if (cursor.hasSelection()) {
                menu->addSeparator();
                menu->addAction(tr("Insert editor selection"), this,
                                [this, path = editor->filePath(), selected = cursor.selection().toPlainText()] {
                    m_prompt->insertPlainText("\n" + path + "\n" + selected + "\n");
                    m_prompt->setFocus();
                });
            }
        }
        menu->exec(m_prompt->viewport()->mapToGlobal(pos));
    });
    inputLayout->addWidget(m_prompt);
    auto *row = new QHBoxLayout;
    row->setSpacing(4);
    inputLayout->addLayout(row);
    m_attachFiles = new QToolButton;
    m_attachFiles->setObjectName("assistantAttachButton");
    m_attachFiles->setText("+");
    m_attachFiles->setToolTip(tr("Attach files…"));
    m_attachFiles->setAccessibleName(m_attachFiles->toolTip());
    row->addWidget(m_attachFiles);
    connect(m_attachFiles, &QToolButton::clicked, this, [this] {
        const auto folder = m_workspace;
        const auto files = QFileDialog::getOpenFileNames(this, tr("Attach files…"), folder);
        QStringList errors;
        for (const auto &file : files) {
            const auto result = m_attachments->addFile(file, folder, m_supportsImages);
            if (result == AssistantAttachments::Added) continue;
            const auto reason = result == AssistantAttachments::ImageUnsupported ? tr("Choose a model that supports images.")
                              : result == AssistantAttachments::UnsupportedFile ? tr("Unsupported file type or text encoding.")
                              : tr("Could not read file.");
            errors << QFileInfo(file).fileName() + " — " + reason;
        }
        if (!errors.isEmpty()) showError(errors.join('\n'));
        updateControls();
    });
    m_reviewer = new CompactSelector;
    m_reviewer->setObjectName("assistantReviewer");
    m_reviewer->setAccessibleName(tr("Approval mode"));
    m_reviewer->setFixedHeight(controlHeight);
    m_reviewer->setStyleSheet(compactStyle);
    row->addWidget(m_reviewer);
    row->addStretch();
    m_picker = new AssistantModelPicker(composer);
    m_picker->setFixedHeight(controlHeight);
    m_model = m_picker->modelBox();
    row->addWidget(m_picker);
    m_send = new QPushButton(QStringLiteral("↑"));
    m_send->setObjectName("assistantSend");
    m_stop = new QPushButton(QStringLiteral("■"));
    m_stop->setObjectName("assistantStop");
    m_stop->setToolTip(tr("Stop"));
    m_stop->setAccessibleName(tr("Stop"));
    row->addWidget(m_send);
    row->addWidget(m_stop);
    connect(promptEdit, &AssistantPrompt::sendRequested, this, &AssistantPanel::sendMessage);
    connect(m_connect, &QPushButton::clicked, this, [this] {
        if (m_workspace.isEmpty()) m_project->showPopup();
        else openConnection();
    });
    connect(m_login, &QPushButton::clicked, this, &AssistantPanel::login);
    connect(m_send, &QPushButton::clicked, this, &AssistantPanel::sendMessage);
    connect(m_stop, &QPushButton::clicked, this, &AssistantPanel::interrupt);
    connect(m_prompt, &QPlainTextEdit::textChanged, this, &AssistantPanel::updateControls);
    connect(m_new, &QToolButton::clicked, this, [this] {
        if (m_workspace.isEmpty()) { m_project->showPopup(); return; }
        if (!discardDraft()) return;
        if (m_conversation.state() == AssistantConversation::Ready && m_modelLoaded) {
            if (!m_conversation.thread().isEmpty())
                m_client.request("thread/unsubscribe", {{"threadId", m_conversation.thread()}}, {});
            m_conversation.setThread({});
            resetHistoryPages();
            m_history->clear();
            m_lastDiff.clear();
            m_fileChanges.clear();
            m_prompt->clear();
            m_attachments->clear();
            m_status->hide();
            if (!m_loginRequired || m_signedIn) listSessions();
            updateControls();
        } else {
            newConversation();
            openConnection();
        }
        m_prompt->setFocus();
    });
    connect(m_recent, &QToolButton::clicked, this, [this] {
        if (!m_recent->isChecked() && !m_conversation.thread().isEmpty()) showTranscript();
        else listSessions();
        updateControls();
    });
    connect(m_connection, &QComboBox::currentIndexChanged, this, [this] {
        const auto selected = m_connection->currentData().toString();
        m_providerOverride = selected == "configured" || (selected == "deepseek" && m_configuredDeepSeek)
                ? QString() : selected;
        m_settings->setProviderOverride(m_providerOverride);
        newConversation();
        openConnection();
    });
    connect(m_reviewer, &QComboBox::activated, this, [this] {
        m_selectedReviewer = m_reviewer->currentData().toString();
        updateControls();
    });
    connect(m_model, &QComboBox::currentIndexChanged, this, &AssistantPanel::updateModelControls);
    connect(m_diff, &QPushButton::clicked, this, [this] {
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Changes in this turn"));
        auto *layout = new QVBoxLayout(&dialog);
        auto *view = new QPlainTextEdit(m_lastDiff);
        view->setObjectName("assistantDiff");
        view->setReadOnly(true);
        layout->addWidget(view);
        dialog.resize(720, 480);
        dialog.exec();
    });
    connect(&m_client, &CodexClient::ready, this, &AssistantPanel::initializeConnection);
    connect(&m_client, &CodexClient::failed, this, &AssistantPanel::disconnected);
    connect(&m_client, &CodexClient::notification, this, &AssistantPanel::notify);
    connect(&m_client, &CodexClient::serverRequest, this, &AssistantPanel::approval);
    connect(settings->app, &LiteApi::IApplication::aboutToQuit, this, &AssistantPanel::resetConnection);
    connect(settings->app->optionManager(), &LiteApi::IOptionManager::applyOption, this, [this](const QString &page) {
        if (page == "appearance/assistantfont") applyChatFont();
    });
    applyChatFont();
    updateControls();
}

void AssistantPanel::applyChatFont()
{
    const auto font = m_settings->chatFont();
    const auto quotedFamily = [](QString family) {
        return family.replace('\\', "\\\\").replace('"', "\\\"");
    };
    setStyleSheet(QStringLiteral(
        "QTextBrowser#assistantReply, QTextBrowser#assistantUserMessage, QPlainTextEdit#assistantPrompt, "
        "QTreeWidget#assistantSessions, QToolButton#assistantActivity, QToolButton#assistantActivityGroup, QLabel#assistantSentFile "
        "{ font-family: \"%1\"; font-size: %2pt; } "
        "QTextBrowser#assistantToolOutput, QPlainTextEdit#assistantDiff, QPlainTextEdit#assistantApprovalDetails "
        "{ font-family: \"%3\"; font-size: %2pt; }")
        .arg(quotedFamily(font.family()), QString::number(font.pointSize()),
             quotedFamily(QFontDatabase::systemFont(QFontDatabase::FixedFont).family())));
    m_prompt->ensurePolished();
    m_prompt->setFixedHeight(m_prompt->fontMetrics().lineSpacing()*3 + 10);
}

bool AssistantPanel::deepSeek() const
{
    return m_connection->currentData() == "deepseek";
}

void AssistantPanel::updateControls()
{
    const bool turning = m_conversation.turning();
    const bool busy = turning || m_conversation.state() == AssistantConversation::Resuming;
    m_new->setEnabled(!busy && m_conversation.state() != AssistantConversation::Connecting);
    m_project->setEnabled(!busy);
    m_prompt->setEnabled(m_conversation.state() != AssistantConversation::Resuming);
    m_recent->setEnabled(m_conversation.state() == AssistantConversation::Ready && m_modelLoaded && (!m_loginRequired || m_signedIn));
    m_sessions->setEnabled(m_conversation.state() == AssistantConversation::Ready);
    m_connection->setEnabled(!busy);
    m_connect->setVisible(m_conversation.state() == AssistantConversation::Offline && !m_workspace.isEmpty());
    m_login->setVisible(m_conversation.state() == AssistantConversation::Ready && m_loginRequired && !m_signedIn);
    m_diff->setVisible(!m_lastDiff.isEmpty());
    const bool hasText = !m_prompt->toPlainText().trimmed().isEmpty();
    const bool textOnly = hasText && !m_attachments->count();
    const bool unsupportedImage = !m_supportsImages && m_attachments->containsImages();
    const bool canStart = m_conversation.state() == AssistantConversation::Ready && m_modelLoaded
                          && (!m_loginRequired || m_signedIn) && (hasText || m_attachments->count())
                          && !unsupportedImage && (m_conversation.thread().isEmpty() || m_sessions->isHidden());
    m_send->setVisible(!turning || (textOnly && !m_conversation.turn().isEmpty()));
    m_send->setEnabled(canStart || (textOnly && m_conversation.canSteer()));
    m_send->setAccessibleName(turning ? tr("Add to current turn") : tr("Send"));
    m_attachFiles->setEnabled(m_conversation.state() == AssistantConversation::Ready && m_modelLoaded);
    m_attachmentRow->setVisible(m_attachments->count() > 0);
    m_attachmentRow->setEnabled(!busy);
    if (unsupportedImage) m_send->setToolTip(tr("Choose a model that supports images."));
    else m_send->setToolTip(m_send->accessibleName() + " (Shift+Enter)");
    m_stop->setVisible(turning);
    m_stop->setEnabled(m_conversation.canInterrupt());
    const bool canEditSettings = turning || m_conversation.state() == AssistantConversation::Ready;
    m_picker->setEnabled(canEditSettings && m_modelLoaded && m_model->count() > 0);
    m_picker->setNextTurn(turning);
    m_reviewer->setEnabled(canEditSettings && m_reviewer->count() > 1);
    const auto approvalHint = m_reviewer->currentData() == "never" ? tr("No escalation") : tr("Approval mode");
    const QString nextTurnHint = turning ? tr("Changes apply to the next turn.") : QString();
    m_reviewer->setToolTip(nextTurnHint.isEmpty() ? approvalHint : approvalHint + '\n' + nextTurnHint);
    m_reviewer->setAccessibleDescription(nextTurnHint);
}

void AssistantPanel::resetConnection()
{
    if (auto *lookup = std::exchange(m_keyLookup, nullptr)) {
        lookup->disconnect(this);
        lookup->cancel();
        lookup->deleteLater();
    }
    m_client.stop();
    const auto approvals = m_approvals;
    for (auto dialog : approvals) {
        if (!dialog) continue;
        dialog->disconnect(this);
        dialog->reject();
    }
    m_approvals.clear();
    m_conversation.disconnect();
    resetHistoryPages();
    ++m_listGeneration;
    m_sessionList->clear();
    m_sessions->hide();
    m_recent->setChecked(false);
    m_more->hide();
    m_listWorkspace.clear();
    m_connection->setToolTip({});
    m_history->finishTurn();
    m_fileChanges.clear();
    m_lastDiff.clear();
    m_models = {};
    m_requirements = {};
    m_initialPolicy = QJsonValue();
    m_selectedReviewer.clear();
    m_reviewer->clear();
    m_picker->reset();
    m_provider.clear();

    m_login->setEnabled(true);
    m_allowFast = true;
    m_signedIn = m_loginRequired = m_modelLoaded = false;
    updateControls();
}

void AssistantPanel::newConversation()
{
    resetConnection();
    m_history->clear();
    m_history->show();
    m_prompt->clear();
    m_attachments->clear();
    m_lastDiff.clear();
    updateControls();
}

void AssistantPanel::settingsChanged(bool changedKey)
{
    if (m_program != m_settings->program() || (m_providerOverride == "deepseek" && changedKey)) {
        newConversation();
        if (isVisible())
            openConnection();
    }
}

void AssistantPanel::openConnection()
{
    if (m_conversation.state() != AssistantConversation::Offline)
        return;
    if (!m_providerOverride.isEmpty() && m_connection->findData("configured") < 0)
        m_connection->addItem(tr("Codex default"), "configured");
    m_program = m_settings->program();
    if (m_program.isEmpty()) {
        showError(tr("Codex executable not found."));
        return;
    }
    if (m_workspace.isEmpty()) {
        m_status->setText(tr("Select project folder"));
        m_status->show();
        updateControls();
        return;
    }
    m_login->setEnabled(true);
    m_conversation.beginConnection();
    m_status->show();
    m_status->setText(tr("Connecting to Codex…"));
    updateControls();
    if (m_providerOverride != "deepseek") {
        startConnection();
        return;
    }
    const QString key = m_settings->explicitApiKey();
    if (!key.isEmpty()) {
        startConnection(key);
        return;
    }

    auto *lookup = new QFutureWatcher<QString>(this);
    m_keyLookup = lookup;
    connect(lookup, &QFutureWatcher<QString>::finished, this, [this, lookup] {
        if (lookup != m_keyLookup) return;
        m_keyLookup = nullptr;
        const QString key = lookup->result();
        lookup->deleteLater();
        startConnection(key);
    });
    lookup->setFuture(AssistantKeyStore::readAsync());
}

void AssistantPanel::startConnection(const QString &key)
{
    auto env = QProcessEnvironment::systemEnvironment();
    QStringList args{"app-server"};
    if (m_providerOverride == "deepseek") {
        if (key.isEmpty()) {
            m_conversation.disconnect();
            showError(tr("Enter a DeepSeek API key in AI Assistant settings."));
            updateControls();
            return;
        }
        env.insert("DEEPSEEK_API_KEY", key);
        const QString catalog = m_settings->app->resourcePath() + "/aiassistant/deepseek.json";
        args << "-c" << "model_provider=\"liteide_deepseek\"" << "-c" << "model=\"deepseek-flash\""
             << "-c" << "model_providers.liteide_deepseek.name=\"DeepSeek\""
             << "-c" << "model_providers.liteide_deepseek.base_url=\"https://api.deepseek.com/\""
             << "-c" << "model_providers.liteide_deepseek.wire_api=\"responses\""
             << "-c" << "model_providers.liteide_deepseek.env_key=\"DEEPSEEK_API_KEY\""
             << "-c" << "model_catalog_json=" + tomlString(catalog);
    } else if (m_providerOverride == "chatgpt") {
        args << "-c" << "model_provider=\"openai\"";
    }
    m_client.start(m_program, args, env, m_workspace);
}

void AssistantPanel::showError(const QString &error)
{
    m_status->show();
    m_status->setText(error);
    m_status->setToolTip(m_program);
}

void AssistantPanel::disconnected(const QString &error)
{
    resetConnection();
    showError(m_program + "\n" + error);
}

void AssistantPanel::initializeConnection(const QString &version)
{
    m_status->setToolTip(version);
    m_client.request("config/read", {{"includeLayers", false}, {"cwd", m_workspace}}, [this](const QJsonObject &result, const QString &error) {
        if (!error.isEmpty()) { disconnected(error); return; }
        const auto config = result.value("config").toObject();
        m_provider = config.value("model_provider").toString("openai");
        m_configuredModel = config.value("model").toString();
        m_configuredSpeed = config.value("service_tier").toString();
        m_allowFast = config.value("features").toObject().value("fast_mode").toBool(true);
        m_configuredEffort = config.value("model_reasoning_effort").toString();
        m_configuredReviewer = config.value("approvals_reviewer").toString("user");
        if (m_configuredReviewer == "guardian_subagent") m_configuredReviewer = "auto_review";
        m_configuredPolicy = config.value("approval_policy");
        if (m_configuredPolicy == "never") m_configuredReviewer = "never";
        if (m_providerOverride.isEmpty()) {
            // Select the effective provider without restarting the process that supplied it.
            const QSignalBlocker blocker(m_connection);
            m_connection->removeItem(m_connection->findData("configured"));
            QString choice = "chatgpt";
            m_configuredDeepSeek = m_provider == "deepseek" || m_provider == "liteide_deepseek";
            if (m_configuredDeepSeek) {
                choice = "deepseek";
            } else if (m_provider != "openai") {
                choice = "configured";
                const auto provider = config.value("model_providers").toObject().value(m_provider).toObject();
                const auto name = provider.value("name").toString(m_provider);
                m_connection->addItem(name, choice);
            }
            m_connection->setCurrentIndex(m_connection->findData(choice));
        }
        m_client.request("configRequirements/read", {}, [this](const QJsonObject &result, const QString &error) {
            m_canReadRequirements = error.isEmpty();
            m_requirements = result.value("requirements").toObject();
            const auto flags = m_requirements.value("featureRequirements").toObject();
            m_allowFast = m_allowFast && flags.value("fast_mode").toBool(true);
            if (deepSeek() || m_provider != "openai") {
                m_conversation.ready();
                m_status->hide();
                loadModels();
                return;
            }
            m_client.request("account/read", {}, [this](const QJsonObject &result, const QString &error) {
                if (!error.isEmpty()) { disconnected(error); return; }
                const auto account = result.value("account").toObject();
                m_signedIn = account.value("type") == "chatgpt" || account.value("type") == "chatgptAuthTokens";
                if (m_providerOverride.isEmpty() && account.value("type") == "apiKey") {
                    const QSignalBlocker blocker(m_connection);
                    m_connection->addItem("OpenAI API", "configured");
                    m_connection->setCurrentIndex(m_connection->findData("configured"));
                }
                m_loginRequired = m_providerOverride == "chatgpt" || (account.isEmpty() && result.value("requiresOpenaiAuth").toBool(true));
                m_connection->setToolTip(account.value("email").toString());
                m_status->hide();
                m_conversation.ready();
                updateControls();
                loadModels();
            });
        });
    });
}

void AssistantPanel::loadModels(const QString &cursor)
{
    QJsonObject params{{"modelProvider", m_provider}};
    if (!cursor.isEmpty())
        params.insert("cursor", cursor);
    m_client.request("model/list", params, [this](const QJsonObject &result, const QString &error) {
        if (!error.isEmpty()) { disconnected(error); return; }
        for (const auto &value : result.value("data").toArray())
            m_models.append(value);
        const auto next = result.value("nextCursor").toString();
        if (!next.isEmpty()) { loadModels(next); return; }
        QString selected = m_configuredModel;
        for (const auto &value : std::as_const(m_models)) {
            const auto model = value.toObject();
            const auto id = model.value("model").toString();
            if (selected.isEmpty() && model.value("isDefault").toBool())
                selected = id;
            m_model->addItem(model.value("displayName").toString(id), id);
        }
        if (!selected.isEmpty() && m_model->findData(selected) < 0 && m_providerOverride.isEmpty())
            m_model->addItem(selected, selected);
        m_model->setCurrentIndex(qMax(0, m_model->findData(selected)));
        m_modelLoaded = true;
        if (!m_loginRequired || m_signedIn) listSessions();
        updateModelControls();
        updateControls();
    });
}

void AssistantPanel::updateModelControls()
{
    m_supportsImages = false;
    m_reviewer->clear();
    const auto policies = m_requirements.value("allowedApprovalPolicies");
    const auto allowedPolicies = policies.toArray();
    const bool canRequest = m_canReadRequirements && (!policies.isArray()
            || std::any_of(allowedPolicies.begin(), allowedPolicies.end(), [](const QJsonValue &p) { return p != "never"; }));
    const auto requiredModels = m_requirements.value("autoReview").toObject().value("requiredOnModels").toArray();
    const bool requiresAuto = requiredModels.contains(m_model->currentData().toString());
    if (canRequest) {
        if (!requiresAuto) m_reviewer->addItem(tr("Ask me"), "user");
        m_reviewer->addItem(tr("Auto-review"), "auto_review");
    }
    if (m_canReadRequirements && (!policies.isArray() || allowedPolicies.contains("never")))
        m_reviewer->addItem(tr("No approval prompts"), "never");
    if (m_reviewer->count() == 0) {
        const auto mode = m_configuredReviewer;
        m_reviewer->addItem(mode == "never" ? tr("No approval prompts") :
                            mode == "auto_review" ? tr("Auto-review") : tr("Ask me"), mode);
    }
    const int never = m_reviewer->findData("never");
    if (never >= 0) m_reviewer->setItemData(never, tr("No escalation"), Qt::ToolTipRole);
    const auto choice = m_selectedReviewer.isEmpty() ? m_configuredReviewer : m_selectedReviewer;
    m_reviewer->setCurrentIndex(qMax(0, m_reviewer->findData(choice)));
    QJsonObject selectedModel;
    for (const auto &value : std::as_const(m_models)) {
        const auto model = value.toObject();
        if (model.value("model") == m_model->currentData().toString()) {
            selectedModel = model;
            break;
        }
    }
    m_supportsImages = selectedModel.value("inputModalities").toArray().contains("image");
    m_picker->configure(selectedModel, m_configuredEffort, m_provider == "openai" && m_signedIn && m_allowFast, m_configuredSpeed);
    updateControls();
}

QString AssistantPanel::workspace() const
{
    auto *editor = m_settings->app->editorManager()->currentEditor();
    const auto file = editor && !editor->filePath().isEmpty() ? QFileInfo(editor->filePath()).absoluteFilePath() : QString();
    const auto folders = m_settings->app->fileManager()->folderList();
    QString best;
    for (const auto &root : folders) {
        const QString folder = QDir(root).absolutePath();
        const auto relative = QDir(folder).relativeFilePath(file);
        if (!file.isEmpty() && !QDir::isAbsolutePath(relative) && relative != ".." && !relative.startsWith("../") && folder.size() > best.size())
            best = folder;
    }
    if (!best.isEmpty()) return best;
    if (editor && !editor->filePath().isEmpty()) {
        QDir dir = QFileInfo(file).absoluteDir();
        do {
            if (dir.exists("go.mod") || dir.exists("go.work") || dir.exists(".git")) return dir.absolutePath();
        } while (dir.cdUp());
        return QFileInfo(file).absolutePath();
    }
    return folders.size() == 1 ? folders.first() : QString();
}

void AssistantPanel::sendMessage()
{
    if (!m_send->isEnabled()) return;
    const QString prompt = m_prompt->toPlainText();
    if (m_conversation.canSteer()) {
        steerTurn(prompt);
        return;
    }
    // Capture the submitted settings before thread creation can wait for the server.
    QJsonArray input = m_attachments->inputs();
    if (!prompt.trimmed().isEmpty()) input.prepend(QJsonObject{{"type", "text"}, {"text", prompt}});
    QJsonObject params{{"input", input}};
    const auto model = m_model->currentData().toString();
    if (!model.isEmpty()) params.insert("model", model);
    const auto effort = m_picker->effort();
    if (!effort.isEmpty()) params.insert("effort", effort);
    if (!m_selectedReviewer.isEmpty() && m_canReadRequirements) {
        const auto reviewer = m_reviewer->currentData().toString();
        if (reviewer == "never") params.insert("approvalPolicy", "never");
        else params.insert("approvalsReviewer", reviewer);
    }
    const auto speed = m_picker->speedOverride();
    if (!speed.isEmpty()) params.insert("serviceTierForTurn", speed);
    if (!m_conversation.thread().isEmpty()) {
        startTurn(prompt, std::move(params));
        return;
    }
    showTranscript();
    m_status->hide();
    m_conversation.beginTurn();
    updateControls();
    QJsonObject thread{{"cwd", m_workspace}, {"modelProvider", m_provider}};
    if (!model.isEmpty()) thread.insert("model", model);
    m_client.request("thread/start", thread, [this, prompt, params = std::move(params)](const QJsonObject &result, const QString &error) mutable {
        m_conversation.setThread(result.value("thread").toObject().value("id").toString());
        if (m_conversation.thread().isEmpty()) {
            disconnected(error.isEmpty() ? tr("Invalid response from Codex.") : error);
            return;
        }
        m_initialPolicy = result.contains("approvalPolicy") ? result.value("approvalPolicy") : m_configuredPolicy;
        startTurn(prompt, std::move(params));
    });
}

void AssistantPanel::startTurn(const QString &prompt, QJsonObject params)
{
    m_conversation.beginTurn();
    params.insert("threadId", m_conversation.thread());
    if (params.contains("approvalsReviewer")) {
        params.insert("approvalPolicy", m_initialPolicy.isObject() || m_initialPolicy == "untrusted"
                      ? m_initialPolicy : QJsonValue("on-request"));
    }
    m_fileChanges.clear();
    m_lastDiff.clear();
    updateControls();
    m_client.request("turn/start", params, [this, prompt](const QJsonObject &result, const QString &error) {
        if (!error.isEmpty()) {
            showError(error);
            m_conversation.ready();
        } else {
            const QString id = result.value("turn").toObject().value("id").toString();
            if (id.isEmpty()) {
                m_conversation.ready();
                showError(tr("Invalid response from Codex."));
                updateControls();
                return;
            }
            QList<QPair<QString, QIcon>> attachments;
            for (int i = 0; i < m_attachments->count(); ++i) {
                auto *entry = m_attachments->item(i);
                attachments.append({entry->text(), m_attachments->isTextFile(i) ? QIcon() : entry->icon()});
            }
            m_history->userMessage(prompt, attachments);
            m_attachments->clear();
            if (m_prompt->toPlainText() == prompt) m_prompt->clear();
            m_conversation.acceptTurn(id);
            replayNotifications();
        }
        updateControls();
    });
}

void AssistantPanel::steerTurn(const QString &prompt)
{
    m_conversation.beginSteer();
    updateControls();
    const QJsonArray input{QJsonObject{{"type", "text"}, {"text", prompt}}};
    m_client.request("turn/steer", {{"threadId", m_conversation.thread()}, {"expectedTurnId", m_conversation.turn()},
                                    {"input", input}}, [this, prompt](const QJsonObject &result, const QString &error) {
        const bool accepted = error.isEmpty() && result.value("turnId").toString() == m_conversation.turn();
        if (accepted) {
            m_history->userMessage(prompt, {});
            if (m_prompt->toPlainText() == prompt) m_prompt->clear();
            m_status->hide();
        }
        // A reply or turn/completed can arrive before the steer acknowledgement.
        m_conversation.finishSteer();
        replayNotifications();
        if (!accepted) showError(error.isEmpty() ? tr("Invalid response from Codex.") : error);
        updateControls();
    });
}

void AssistantPanel::interrupt()
{
    if (!m_conversation.canInterrupt()) return;
    m_conversation.beginInterrupt();
    updateControls();
    const auto turn = m_conversation.turn();
    m_client.request("turn/interrupt", {{"threadId", m_conversation.thread()}, {"turnId", turn}},
                     [this, turn](const QJsonObject &, const QString &error) {
        if (error.isEmpty() || turn != m_conversation.turn()) return;
        m_conversation.interruptFailed();
        showError(error);
        updateControls();
    });
}

void AssistantPanel::login()
{
    m_login->setEnabled(false);
    m_client.request("account/login/start", {{"type", "chatgpt"}}, [this](const QJsonObject &result, const QString &error) {
        if (!error.isEmpty()) { m_login->setEnabled(true); showError(error); return; }
        const QUrl url(result.value("authUrl").toString());
        if (url.scheme() != "https" || !QDesktopServices::openUrl(url)) {
            m_login->setEnabled(true);
            showError(tr("Open the login URL in your browser: %1").arg(url.toString()));
        }
    });
}

void AssistantPanel::openLink(const QUrl &url)
{
    if (url.scheme() == "https" || url.scheme() == "http") {
        QDesktopServices::openUrl(url);
        return;
    }
    if (!url.isLocalFile() && (!url.isRelative() || !url.host().isEmpty())) return;
    QString path = url.isLocalFile() ? url.toLocalFile() : url.path();
    if (path.isEmpty()) return;
    static const QRegularExpression lineFragment("^L(\\d+)(?:[-:].*)?$");
    static const QRegularExpression lineSuffix(":(\\d+)$");
    auto match = lineFragment.match(url.fragment());
    if (!match.hasMatch()) {
        match = lineSuffix.match(path);
        if (match.hasMatch()) path.truncate(match.capturedStart());
    }
    const QFileInfo file(QDir(m_workspace), path);
    if (!file.isFile()) return;
    if (match.hasMatch())
        LiteApi::gotoLine(m_settings->app, file.absoluteFilePath(), qMax(0, match.captured(1).toInt()-1), 0, true, true);
    else
        m_settings->app->fileManager()->openEditor(file.absoluteFilePath());
}

void AssistantPanel::replayNotifications()
{
    for (const auto &event : m_conversation.takeNotifications())
        notify(event.method, event.params);
}

void AssistantPanel::notify(const QString &method, const QJsonObject &params)
{
    if (method == "account/login/completed") {
        m_login->setEnabled(true);
        if (!params.value("success").toBool()) showError(params.value("error").toString());
        else { resetConnection(); openConnection(); }
        return;
    }
    if (!m_conversation.matchesThread(params.value("threadId").toString()))
        return;
    if (method != "serverRequest/resolved" && m_conversation.deferNotification(method, params))
        return;
    if (method == "turn/completed" &&
        !m_conversation.completeTurn(params.value("turn").toObject().value("id").toString()))
        return;
    if (method == "serverRequest/resolved" || method == "turn/completed") {
        const auto approvals = m_approvals;
        for (auto box : approvals) {
            if (box && (method == "turn/completed" || box->property("requestId") == params.value("requestId").toVariant())) {
                box->disconnect(this);
                m_approvals.removeAll(box);
                box->reject();
            }
        }
    }
    if (method == "turn/completed") {
        const auto turn = params.value("turn").toObject();
        if (turn.value("itemsView") == "full") {
            for (const auto &item : turn.value("items").toArray())
                renderItem(item.toObject(), true);
        }
        const QString error = turn.value("error").toObject().value("message").toString();
        if (!error.isEmpty()) showError(error);
        else m_status->hide();
        m_history->finishTurn();
        updateControls();
    } else if (method == "error") {
        const auto turn = params.value("turnId").toString();
        if (turn.isEmpty() || m_conversation.acceptsTurnEvent(turn))
            showError(params.value("error").toObject().value("message").toString());
    } else if (!m_conversation.acceptsTurnEvent(params.value("turnId").toString())) {
        return;
    } else if (method == "item/agentMessage/delta") {
        m_history->assistantMessage(params.value("itemId").toString(), params.value("delta").toString(), false);
    } else if (method == "item/started" || method == "item/completed") {
        renderItem(params.value("item").toObject(), method == "item/completed");
    } else if (method == "turn/diff/updated") {
        m_lastDiff = params.value("diff").toString();
        updateControls();
    }
}

void AssistantPanel::renderItem(const QJsonObject &item, bool completed, bool historical)
{
    const auto type = item.value("type").toString();
    if (type == "agentMessage" && completed) {
        m_history->assistantMessage(item.value("id").toString(), item.value("text").toString(), true);
    } else if (type == "commandExecution") {
        const auto command = item.value("command").toString();
        const auto output = item.value("aggregatedOutput").toString();
        const auto exitCode = item.value("exitCode");
        const bool nonzeroExit = exitCode.isDouble() && exitCode.toInt() != 0;
        const QString title = nonzeroExit ? tr("Exit %1 · %2").arg(exitCode.toInt()).arg(command) : command;
        m_history->activity(item.value("id").toString(), title, command + "\n" + output,
                            nonzeroExit || item.value("status") == "failed");
    } else if (type == "fileChange") {
        QStringList files, changes;
        for (const auto &change : item.value("changes").toArray()) {
            const auto path = change.toObject().value("path").toString();
            files << path;
            changes << path + "\n" + change.toObject().value("diff").toString();
        }
        const QString id = item.value("id").toString();
        const QString detail = changes.join('\n');
        if (!historical)
            m_fileChanges.insert(id, detail);
        if (completed)
            m_history->activity(id, files.join(", "), detail, item.value("status") == "failed");
    }
}

void AssistantPanel::approval(const QJsonValue &id, const QString &method, const QJsonObject &params)
{
    const bool permissions = method == "item/permissions/requestApproval";
    if (m_conversation.thread().isEmpty() || params.value("threadId") != m_conversation.thread()) {
        m_client.answer(id, permissions ? QJsonObject{{"permissions", QJsonObject()}}
                                        : QJsonObject{{"decision", "decline"}});
        return;
    }
    const bool command = method == "item/commandExecution/requestApproval";
    auto detail = command ? params.value("command").toString() : m_fileChanges.value(params.value("itemId").toString());
    if (permissions)
        detail = QString::fromUtf8(QJsonDocument(params.value("permissions").toObject()).toJson(QJsonDocument::Indented));
    if (detail.isEmpty())
        detail = QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Indented));
    auto requestCwd = params.value("cwd").toString();
    if (QDir(requestCwd) == QDir(m_workspace)) requestCwd.clear();
    QStringList fields{m_workspace, requestCwd, detail, params.value("reason").toString(),
                       params.value("grantRoot").toString()};
    fields.removeAll(QString());
    const auto text = fields.join('\n');
    const auto preview = approvalPreview(text);

    auto *box = new QDialog(this);
    box->setObjectName("assistantApproval");
    box->setWindowTitle(tr("Codex approval"));
    box->setProperty("requestId", id.toVariant());
    auto *layout = new QVBoxLayout(box);
    auto *question = new QLabel(permissions ? tr("Allow these permissions for this turn?") :
                                command ? tr("Allow this command?") : tr("Allow these file changes?"));
    question->setWordWrap(true);
    layout->addWidget(question);
    auto *view = new QPlainTextEdit(preview);
    view->setObjectName("assistantApprovalDetails");
    view->setReadOnly(true);
    view->setTabChangesFocus(true);
    layout->addWidget(view, 1);
    if (preview != text) {
        auto *showFull = new QCheckBox(tr("Show full text"));
        layout->addWidget(showFull);
        connect(showFull, &QCheckBox::toggled, view, [view, text, preview](bool full) {
            view->setPlainText(full ? text : preview);
        });
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Yes | QDialogButtonBox::No);
    layout->addWidget(buttons);
    buttons->button(QDialogButtonBox::No)->setDefault(true);
    buttons->button(QDialogButtonBox::No)->setFocus();
    connect(buttons, &QDialogButtonBox::accepted, box, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, box, &QDialog::reject);
    const auto available = screen()->availableGeometry();
    box->resize(QSize(640, preview == text ? 240 : 380).boundedTo(available.size() * 0.8));
    if (!available.contains(window()->frameGeometry()))
        box->move(available.center() - box->rect().center());
    box->setAttribute(Qt::WA_DeleteOnClose);
    m_approvals.append(box);
    connect(box, &QDialog::finished, this, [this, id, box, permissions, params](int decision) {
        m_approvals.removeAll(box);
        const bool allow = decision == QDialog::Accepted;
        if (permissions)
            m_client.answer(id, {{"permissions", allow ? params.value("permissions").toObject() : QJsonObject()}, {"scope", "turn"}});
        else
            m_client.answer(id, {{"decision", allow ? "accept" : "decline"}});
    });
    box->open();
}
