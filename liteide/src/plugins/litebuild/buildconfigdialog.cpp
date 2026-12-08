/**************************************************************************
** This file is part of LiteIDE
**
** Copyright (c) 2011-2019 LiteIDE. All rights reserved.
**
** This library is free software; you can redistribute it and/or
** modify it under the terms of the GNU Lesser General Public
** License as published by the Free Software Foundation; either
** version 2.1 of the License, or (at your option) any later version.
**
** This library is distributed in the hope that it will be useful,
** but WITHOUT ANY WARRANTY; without even the implied warranty of
** MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
** Lesser General Public License for more details.
**
** In addition, as a special exception,  that plugins developed for LiteIDE,
** are allowed to remain closed sourced and can be distributed under any license .
** These rights are included in the file LGPL_EXCEPTION.txt in this package.
**
**************************************************************************/
// Module: buildconfigdialog.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "buildconfigdialog.h"
#include "ui_buildconfigdialog.h"
#include "liteenvapi/liteenvapi.h"
#include "liteapi/liteutil.h"

#include <QHeaderView>
#include <QPushButton>
#include <QStandardItemModel>

BuildConfigDialog::BuildConfigDialog(LiteApi::IApplication *app, QWidget *parent)
    : QDialog(parent), m_liteApp(app), ui(new Ui::BuildConfigDialog),
      m_customModel(new QStandardItemModel(0, 3, this))
{
    ui->setupUi(this);
    m_customModel->setHorizontalHeaderLabels({tr("Name"), tr("Value"), tr("SharedValue")});
    ui->customTableView->setModel(m_customModel);
    ui->customTableView->verticalHeader()->hide();
    auto *header = ui->customTableView->horizontalHeader();
    header->setStretchLastSection(false);
    header->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    header->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    connect(ui->showAllParameters, &QCheckBox::toggled, this, &BuildConfigDialog::showAdvancedParameters);
    connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &BuildConfigDialog::saveBuild);
    connect(ui->buttonBox->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, &BuildConfigDialog::saveBuild);
}

BuildConfigDialog::~BuildConfigDialog()
{
    delete ui;
}

void BuildConfigDialog::setBuild(LiteApi::IBuild *build, const QString &buildPath)
{
    m_buildPath = buildPath;
    m_clearGopath = false;
    ui->buildIdLabel->setText(build->id());
    ui->buildFileLabel->setText(buildPath);
    const QString key = "litebuild-custom/" + buildPath;
    auto *settings = m_liteApp->settings();
    ui->projectGopathGroupBox->setVisible(settings->value(key + "#use_custom_gopath", false).toBool());
    ui->customGopathLabel->setText(LiteApi::projectGopathOverride(m_liteApp, key).join(QDir::listSeparator()));

    m_customModel->removeRows(0, m_customModel->rowCount());
    const QHash<QString, QString> labels = {
        {"TargetBaseName", tr("Executable name")}, {"TargetArgs", tr("Program arguments")},
        {"TargetWorkDir", tr("Working directory")}, {"BuildFlags", tr("Shared build flags")},
        {"BuildArgs", tr("Build arguments")}, {"TestArgs", tr("Test arguments")}
    };
    for (auto *parameter : build->customList()) {
        const QString setting = key + "#" + parameter->id();
        auto *name = new QStandardItem(labels.value(parameter->id(), parameter->name()));
        name->setToolTip(parameter->name());
        name->setEditable(false);
        name->setData(parameter->id());
        auto *value = new QStandardItem(settings->value(setting, parameter->value()).toString());
        value->setData(parameter->value());
        value->setEditable(!parameter->isReadOnly());
        auto *shared = new QStandardItem(parameter->sharedValue());
        shared->setEditable(false);
        shared->setEnabled(parameter->hasShared());
        if (parameter->hasShared()) {
            shared->setCheckable(true);
            shared->setCheckState(settings->value(setting + "#shared", true).toBool() ? Qt::Checked : Qt::Unchecked);
        }
        m_customModel->appendRow({name, value, shared});
    }
    showAdvancedParameters(ui->showAllParameters->isChecked());
}

void BuildConfigDialog::showAdvancedParameters(bool show)
{
    static const QStringList advanced = {
        "TargetName", "ForceBuildArgs", "InstallArgs", "BenchmarkArgs", "TestBuildArgs", "TestCoverArgs",
        "ToolCoverArgs", "ToolCoverHtmlArgs", "VetArgs", "GenerateArgs", "DebugName", "DebugTestName",
        "DebugWorkDir", "DebugBuildArgs", "DebugTestBuildArgs", "Makefile", "MakeArgs"
    };
    for (int row = 0; row < m_customModel->rowCount(); ++row) {
        ui->customTableView->setRowHidden(row, !show && advanced.contains(m_customModel->item(row)->data().toString()));
    }
}

void BuildConfigDialog::saveBuild()
{
    if (m_buildPath.isEmpty()) {
        return;
    }
    const QString key = "litebuild-custom/" + m_buildPath;
    if (m_clearGopath) {
        auto *settings = m_liteApp->settings();
        settings->remove(key + "#use_custom_gopath");
        settings->remove(key + "#gopathOverride");
        m_clearGopath = false;
        emit LiteApi::getEnvManager(m_liteApp)->projectEnvironmentChanged();
    }
    for (int row = 0; row < m_customModel->rowCount(); ++row) {
        const QString setting = key + "#" + m_customModel->item(row)->data().toString();
        auto *value = m_customModel->item(row, 1);
        LiteApi::updateAppSetting(m_liteApp, setting, value->text(), value->data().toString());
        auto *shared = m_customModel->item(row, 2);
        if (shared->isCheckable()) {
            LiteApi::updateAppSetting(m_liteApp, setting + "#shared", shared->checkState() == Qt::Checked, true);
        }
    }
}

void BuildConfigDialog::on_customGopathClear_clicked()
{
    m_clearGopath = true;
    ui->projectGopathGroupBox->hide();
}

void BuildConfigDialog::on_customResetAllButton_clicked()
{
    for (int row = 0; row < m_customModel->rowCount(); ++row) {
        auto *value = m_customModel->item(row, 1);
        value->setText(value->data().toString());
        auto *shared = m_customModel->item(row, 2);
        if (shared->isCheckable()) {
            shared->setCheckState(Qt::Checked);
        }
    }
}
