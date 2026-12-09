#include "goplsoption.h"
#include "gopls_global.h"
#include "goplsplugin.h"
#include "liteenvapi/gotoolinstaller.h"
#include "ui_goplsoption.h"

#include <QFileDialog>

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
    connect(ui->browseExecutableButton, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(m_widget, tr("gopls executable"), ui->executablePath->text());
        if (!path.isEmpty()) {
            ui->executablePath->setText(QDir::toNativeSeparators(path));
        }
    });
    connect(ui->executablePath, &QLineEdit::textChanged, this, &GoplsOption::updateRecovery);
    connect(ui->retryButton, &QPushButton::clicked, m_plugin, &GoplsPlugin::retryStart);
    connect(ui->installButton, &QPushButton::clicked, this, [this] {
        m_plugin->installGopls();
        updateRecovery();
    });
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
    ui->executablePath->setText(QDir::toNativeSeparators(LiteApi::goToolPath(m_liteApp, QStringLiteral("gopls"))));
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
    const QString tool = QStringLiteral("gopls");
    const QString path = QDir::fromNativeSeparators(ui->executablePath->text().trimmed());
    const QString program = LiteApi::findGoTool(tool, LiteApi::getGoEnvironment(m_liteApp), path);
    const bool pathSaved = path == LiteApi::goToolPath(m_liteApp, tool);
    const bool invalidPath = !path.isEmpty() && program.isEmpty();
    const bool missing = enabled && path.isEmpty() && program.isEmpty();
    const bool retry = enabled && pathSaved && !program.isEmpty() && m_plugin->canRetryStart();
    if (invalidPath) {
        ui->recoveryLabel->setText(tr("Choose an executable file or clear the path to use automatic detection."));
    } else if (missing) {
        ui->recoveryLabel->setText(tr("gopls was not found. Install it to enable Go language features."));
    } else if (retry) {
        ui->recoveryLabel->setText(tr("gopls could not start. Check the event log, then try again."));
    }
    ui->recoveryLabel->setVisible(invalidPath || missing || retry);
    ui->installButton->setVisible(missing && pathSaved);
    ui->retryButton->setVisible(retry);
}

void GoplsOption::save()
{
    LiteApi::setGoToolPath(m_liteApp, QStringLiteral("gopls"), QDir::fromNativeSeparators(ui->executablePath->text().trimmed()));
    m_liteApp->settings()->setValue(GOPLS_USE_FEATURES, ui->enableCheckBox->isChecked());
    m_liteApp->settings()->setValue(GOPLS_MOUSE_INFO, ui->enableMouseInfoCheckBox->isChecked());
    m_liteApp->settings()->setValue(GOPLS_MOUSE_NAVIGATION, ui->enableMouseNavigationCheckBox->isChecked());
    m_liteApp->settings()->setValue(GOPLS_SHOW_DIAGNOSTICS, ui->diagnosticsCheckBox->isChecked());
}
