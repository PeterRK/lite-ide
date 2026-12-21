#include "assistantsettings.h"
#include "assistantpanel.h"
#include "keystore.h"

#include <QAction>
#include <QCheckBox>
#include <QFileDialog>
#include <QFrame>
#include <QFontComboBox>
#include <QFontDatabase>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

namespace {
const auto pathSetting = "assistant/codexPath";
const auto connectionSetting = "assistant/connection";
const auto fontFamilySetting = "assistant/fontFamily";
const auto fontSizeSetting = "assistant/fontSize";
constexpr int minFontSize = 6, maxFontSize = 48;

class AssistantFontOptions final : public LiteApi::IOption
{
public:
    explicit AssistantFontOptions(AssistantSettings *settings)
        : IOption(settings), settings(settings), group(new QGroupBox(name()))
    {
        auto *row = new QHBoxLayout(group);
        auto *familyLabel = new QLabel(QCoreApplication::translate("OutputOption", "Family:"));
        family = new QFontComboBox;
        family->setObjectName("assistantFontFamily");
        familyLabel->setBuddy(family);
        row->addWidget(familyLabel);
        row->addWidget(family);
        auto *sizeLabel = new QLabel(QCoreApplication::translate("OutputOption", "Size:"));
        size = new QSpinBox;
        size->setObjectName("assistantFontSize");
        size->setRange(minFontSize, maxFontSize);
        sizeLabel->setBuddy(size);
        row->addWidget(sizeLabel);
        row->addWidget(size);
        row->addStretch();
    }
    ~AssistantFontOptions() override { delete group; }
    QWidget *widget() override { return group; }
    QString name() const override { return AssistantSettings::tr("AI Assistant"); }
    QString mimeType() const override { return "appearance/assistantfont"; }
    void load() override
    {
        const QFont font = settings->chatFont();
        family->setCurrentFont(font);
        size->setValue(font.pointSize());
    }
    void save() override
    {
        auto *store = settings->app->settings();
        store->setValue(fontFamilySetting, family->currentFont().family());
        store->setValue(fontSizeSetting, size->value());
    }
private:
    AssistantSettings *settings;
    QGroupBox *group;
    QFontComboBox *family;
    QSpinBox *size;
};
}

class AssistantOptions : public LiteApi::IOption
{
    Q_OBJECT
public:
    explicit AssistantOptions(AssistantSettings *settings)
        : IOption(settings), settings(settings), page(new QWidget)
    {
        auto *layout = new QVBoxLayout(page);
        layout->setContentsMargins(16, 14, 16, 14);
        auto *content = new QWidget;
        content->setMaximumWidth(page->fontMetrics().averageCharWidth() * 72);
        layout->addWidget(content);
        layout->addStretch();
        auto *form = new QVBoxLayout(content);
        form->setContentsMargins(0, 0, 0, 0);
        form->setSpacing(6);
        const auto heading = [form](const QString &title, QWidget *field) {
            auto *label = new QLabel(title);
            auto font = label->font();
            font.setBold(true);
            label->setFont(font);
            label->setBuddy(field);
            form->addWidget(label);
        };
        path = new QLineEdit;
        path->setObjectName("assistantExecutable");
        heading(tr("Codex executable"), path);
        auto *row = new QHBoxLayout;
        path->setPlaceholderText(tr("Find codex on PATH"));
        row->addWidget(path, 1);
        auto *browse = new QPushButton(tr("Browse…"));
        row->addWidget(browse);
        form->addLayout(row);
        auto *detection = new QHBoxLayout;
        status = new QLabel;
        status->setWordWrap(true);
        status->setTextFormat(Qt::PlainText);
        status->setTextInteractionFlags(Qt::TextSelectableByMouse);
        detection->addWidget(status);
        auto *detect = new QPushButton(tr("Detect"));
        detect->setFlat(true);
        detect->setStyleSheet("QPushButton { background: transparent; border: none; padding: 2px 5px; }"
                             "QPushButton:hover, QPushButton:focus { text-decoration: underline; }");
        detection->addWidget(detect);
        detection->addStretch();
        form->addLayout(detection);
        form->addSpacing(8);
        auto *line = new QFrame;
        line->setFrameShape(QFrame::HLine);
        form->addWidget(line);
        form->addSpacing(8);
        key = new QLineEdit;
        key->setObjectName("assistantKey");
        key->setEchoMode(QLineEdit::Password);
        heading(tr("DeepSeek API key"), key);
        key->setPlaceholderText(tr("Use stored key or DEEPSEEK_API_KEY"));
        form->addWidget(key);
        remember = new QCheckBox(tr("Remember this key"));
        form->addWidget(remember);
        connect(browse, &QPushButton::clicked, this, [this] {
            const auto selected = QFileDialog::getOpenFileName(page, tr("Codex executable"), path->text());
            if (!selected.isEmpty()) {
                path->setText(selected);
                probe();
            }
        });
        connect(detect, &QPushButton::clicked, this, [this] {
            probe();
            if (path->text().trimmed() == this->settings->app->settings()->value(pathSetting).toString())
                this->settings->detect();
        });

    }
    ~AssistantOptions() override { delete page; }
    QWidget *widget() override { return page; }
    QString name() const override { return tr("AI Assistant"); }
    QString mimeType() const override { return "option/assistant"; }
    void load() override
    {
        path->setText(settings->app->settings()->value(pathSetting).toString());
        key->clear();
        remember->setChecked(false);
        probe();
    }
    void save() override
    {
        settings->app->settings()->setValue(pathSetting, path->text().trimmed());
        const bool changedKey = !key->text().trimmed().isEmpty();
        if (changedKey) {
            settings->sessionKey = key->text().trimmed();
            if (remember->isChecked() && !AssistantKeyStore::save(settings->sessionKey))
                QMessageBox::information(page, name(), tr("Credential store unavailable. The key will be used for this session."));
            key->clear();
        }
        settings->detect(changedKey);
    }
private:
    void probe()
    {
        const int generation = ++probeGeneration;
        const QString exe = AssistantSettings::findCodex(path->text().trimmed());
        path->setPlaceholderText(path->text().isEmpty() && !exe.isEmpty() ? exe : tr("Find codex on PATH"));
        status->setToolTip(exe);
        if (exe.isEmpty()) {
            status->setText(tr("Codex executable not found."));
            return;
        }
        status->setText(exe);
        status->setTextInteractionFlags(Qt::TextSelectableByMouse);
        auto *process = new QProcess(this);
        connect(process, &QProcess::finished, this, [this, process, exe, generation](int code) {
            if (generation == probeGeneration && code == 0)
                status->setText(QString::fromUtf8(process->readAllStandardOutput()).trimmed());
            process->deleteLater();
        });
        connect(process, &QProcess::errorOccurred, this, [this, process, generation] {
            if (generation == probeGeneration)
                status->setText(process->errorString());
            process->deleteLater();
        });
        CodexClient::launch(process, exe, {"--version"});
        QTimer::singleShot(3000, process, [process] { process->kill(); });
    }
    AssistantSettings *settings;
    QWidget *page;
    QLineEdit *path, *key;
    QLabel *status;
    QCheckBox *remember;
    int probeGeneration = 0;
};

AssistantSettings::AssistantSettings(LiteApi::IApplication *app)
    : IOptionFactory(app), app(app)
{
    connect(app, &LiteApi::IApplication::loaded, this, [this] { m_loaded = true; });
    app->optionManager()->addFactory(this);
    detect();
}

LiteApi::IOption *AssistantSettings::create(const QString &mime)
{
    if (mime == "appearance/assistantfont")
        return new AssistantFontOptions(this);
    return mime == "option/assistant" ? new AssistantOptions(this) : nullptr;
}

QFont AssistantSettings::chatFont() const
{
    const QFont system = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    const int defaultSize = system.pointSize() > 0 ? qMin(10, system.pointSize()) : 10;
    return QFont(app->settings()->value(fontFamilySetting, system.family()).toString(),
                 qBound(minFontSize, app->settings()->value(fontSizeSetting, defaultSize).toInt(), maxFontSize));
}

QString AssistantSettings::findCodex(const QString &path)
{
    return QStandardPaths::findExecutable(path.isEmpty() ? QStringLiteral("codex") : path);
}

QString AssistantSettings::program() const
{
    return findCodex(app->settings()->value(pathSetting).toString());
}

QString AssistantSettings::providerOverride() const
{
    const auto provider = app->settings()->value(connectionSetting).toString();
    return provider == "chatgpt" || provider == "deepseek" ? provider : QString();
}

void AssistantSettings::setProviderOverride(const QString &provider)
{
    if (provider.isEmpty())
        app->settings()->remove(connectionSetting);
    else
        app->settings()->setValue(connectionSetting, provider);
}

QString AssistantSettings::explicitApiKey() const
{
    return sessionKey.isEmpty() ? qEnvironmentVariable("DEEPSEEK_API_KEY") : sessionKey;
}

void AssistantSettings::detect(bool changedKey)
{
    const bool available = !program().isEmpty();
    if (!m_action && available) {
        auto *frame = new QFrame(app->mainWindow());
        frame->setObjectName("assistantPanelFrame");
        frame->setStyleSheet(QStringLiteral(
            "QFrame#assistantPanelFrame { border: 1px solid rgba(128, 128, 128, 90); border-radius: 6px; }"));
        m_container = frame;
        m_container->hide();
        auto *layout = new QVBoxLayout(m_container);
        layout->setContentsMargins(0, 0, 0, 0);
        m_action = app->toolWindowManager()->addToolWindow(Qt::RightDockWidgetArea, m_container,
                                                          "AiAssistant", tr("AI Assistant"), false);
        connect(m_action, &QAction::toggled, this, [this, layout](bool visible) {
            if (visible && !m_panel) {
                m_panel = new AssistantPanel(this, m_container);
                layout->addWidget(m_panel);
            }
            if (visible && m_loaded)
                m_panel->openConnection();
        });
    }
    if (m_action) {
        if (!available)
            m_action->setChecked(false);
        m_action->setVisible(available);
        m_action->setEnabled(available);
    }
    if (m_panel)
        m_panel->settingsChanged(changedKey);
}

#include "assistantsettings.moc"
