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
// Module: buildconfigoption.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "buildconfigoption.h"
#include "ui_buildconfigoption.h"
#include "liteapi/liteutil.h"
#include "litebuild.h"
#include "litebuild_global.h"

#include <QHeaderView>
#include <QPushButton>
#include <QStandardItemModel>

BuildConfigOption::BuildConfigOption(LiteApi::IApplication *app, LiteBuild *build, QObject *parent)
    : LiteApi::IOption(parent), m_liteApp(app), m_build(build),
      m_widget(new QWidget), ui(new Ui::BuildConfigOption),
      m_customModel(new QStandardItemModel(0, 3, this))
{
    ui->setupUi(m_widget);
    m_customModel->setHorizontalHeaderLabels({tr("Name"), tr("Value"), tr("SharedValue")});
    ui->customTableView->setModel(m_customModel);
    ui->customTableView->verticalHeader()->hide();
    auto *header = ui->customTableView->horizontalHeader();
    header->setStretchLastSection(false);
    header->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    header->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    connect(ui->showAllParameters, &QCheckBox::toggled, this, &BuildConfigOption::showAdvancedParameters);
    connect(ui->customResetAllButton, &QPushButton::clicked, this, &BuildConfigOption::resetParameters);
}

BuildConfigOption::~BuildConfigOption()
{
    delete ui;
    delete m_widget;
}

QString BuildConfigOption::name() const
{
    return m_widget->windowTitle();
}

QString BuildConfigOption::mimeType() const
{
    return LITEBUILD_CONFIG_OPTION;
}

void BuildConfigOption::load()
{
    const auto [build, path] = m_build->configurationTarget();
    m_customModel->removeRows(0, m_customModel->rowCount());
    m_buildPath = build ? path : QString();
    const bool available = !m_buildPath.isEmpty();
    ui->customTableView->setEnabled(available);
    ui->customResetAllButton->setEnabled(available);
    ui->showAllParameters->setEnabled(available);
    ui->buildIdLabel->setText(available ? build->id() : QString());
    ui->buildFileLabel->setText(available ? path : tr("Open a Go file or go.mod to configure the build."));
    if (!available) return;

    const QString key = "litebuild-custom/" + m_buildPath;
    auto *settings = m_liteApp->settings();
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

void BuildConfigOption::showAdvancedParameters(bool show)
{
    static const QStringList advanced = {
        "TargetName", "BenchmarkArgs", "VetArgs", "DebugName", "DebugTestName",
        "DebugWorkDir", "DebugBuildArgs", "DebugTestBuildArgs"
    };
    for (int row = 0; row < m_customModel->rowCount(); ++row) {
        ui->customTableView->setRowHidden(row, !show && advanced.contains(m_customModel->item(row)->data().toString()));
    }
    // The header can size itself before the model has any visible rows.
    ui->customTableView->resizeColumnToContents(0);
    ui->customTableView->resizeColumnToContents(2);
}

void BuildConfigOption::save()
{
    if (m_buildPath.isEmpty()) {
        return;
    }
    const QString key = "litebuild-custom/" + m_buildPath;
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

void BuildConfigOption::resetParameters()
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
