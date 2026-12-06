#include "goplsoption.h"
#include "gopls_global.h"
#include "goplsplugin.h"
#include "ui_goplsoption.h"

GoplsOption::GoplsOption(LiteApi::IApplication *app, GoplsPlugin *plugin, QObject *parent)
    : LiteApi::IOption(parent), m_liteApp(app), m_plugin(plugin), m_widget(new QWidget), ui(new Ui::GoplsOption)
{
    ui->setupUi(m_widget);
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
    ui->enableCheckBox->setChecked(m_liteApp->settings()->value(GOPLS_USE_FEATURES, false).toBool());
    ui->diagnosticsCheckBox->setChecked(m_liteApp->settings()->value(GOPLS_SHOW_DIAGNOSTICS, false).toBool());
    updateRecovery();
}

void GoplsOption::updateRecovery()
{
    const bool available = ui->enableCheckBox->isChecked() && m_plugin->canRetryStart();
    ui->recoveryLabel->setVisible(available);
    ui->retryButton->setVisible(available);
}

void GoplsOption::save()
{
    m_liteApp->settings()->setValue(GOPLS_USE_FEATURES, ui->enableCheckBox->isChecked());
    m_liteApp->settings()->setValue(GOPLS_SHOW_DIAGNOSTICS, ui->diagnosticsCheckBox->isChecked());
}
