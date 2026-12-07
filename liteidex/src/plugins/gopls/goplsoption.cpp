#include "goplsoption.h"
#include "gopls_global.h"
#include "goplsplugin.h"
#include "ui_goplsoption.h"

GoplsOption::GoplsOption(LiteApi::IApplication *app, GoplsPlugin *plugin, QObject *parent)
    : LiteApi::IOption(parent), m_liteApp(app), m_plugin(plugin), m_widget(new QWidget), ui(new Ui::GoplsOption)
{
    ui->setupUi(m_widget);
#ifdef Q_OS_MACOS
    const QString modifier = QStringLiteral("⌘");
#else
    const QString modifier = QStringLiteral("Ctrl");
#endif
    ui->enableMouseNavigationCheckBox->setText(tr("Go to definition with %1+click").arg(modifier));
    connect(ui->retryButton, &QPushButton::clicked, m_plugin, &GoplsPlugin::retryStart);
    connect(ui->enableCheckBox, &QCheckBox::toggled, this, &GoplsOption::updateRecovery);
    connect(m_plugin, &GoplsPlugin::startFailureChanged, this, &GoplsOption::updateRecovery);
    connect(app->editorManager(), &LiteApi::IEditorManager::currentEditorChanged, this, &GoplsOption::updateRecovery);
    updateRecovery();
}

GoplsOption::~GoplsOption()
{
    delete ui;
    delete m_widget;
}

QWidget *GoplsOption::widget() { return m_widget; }
QString GoplsOption::name() const { return "Gopls"; }
QString GoplsOption::mimeType() const { return OPTION_GOPLS; }

void GoplsOption::load()
{
    ui->enableCheckBox->setChecked(m_liteApp->settings()->value(GOPLS_USE_FEATURES, true).toBool());
    ui->enableMouseInfoCheckBox->setChecked(m_liteApp->settings()->value(GOPLS_MOUSE_INFO, true).toBool());
    ui->enableMouseNavigationCheckBox->setChecked(m_liteApp->settings()->value(GOPLS_MOUSE_NAVIGATION, true).toBool());
    ui->diagnosticsCheckBox->setChecked(m_liteApp->settings()->value(GOPLS_SHOW_DIAGNOSTICS, false).toBool());
    updateRecovery();
}

void GoplsOption::updateRecovery()
{
    const bool enabled = ui->enableCheckBox->isChecked();
    ui->diagnosticsCheckBox->setEnabled(enabled);
    ui->enableMouseInfoCheckBox->setEnabled(enabled);
    ui->enableMouseNavigationCheckBox->setEnabled(enabled);
    const bool available = enabled && m_plugin->canRetryStart();
    ui->recoveryLabel->setVisible(available);
    ui->retryButton->setVisible(available);
}

void GoplsOption::save()
{
    m_liteApp->settings()->setValue(GOPLS_USE_FEATURES, ui->enableCheckBox->isChecked());
    m_liteApp->settings()->setValue(GOPLS_MOUSE_INFO, ui->enableMouseInfoCheckBox->isChecked());
    m_liteApp->settings()->setValue(GOPLS_MOUSE_NAVIGATION, ui->enableMouseNavigationCheckBox->isChecked());
    m_liteApp->settings()->setValue(GOPLS_SHOW_DIAGNOSTICS, ui->diagnosticsCheckBox->isChecked());
}
