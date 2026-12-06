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
// Module: liteenvoption.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "liteenvoption.h"
#include "liteenvapi/liteenvapi.h"
#include "ui_liteenvoption.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <utility>

LiteEnvOption::LiteEnvOption(LiteApi::IApplication *app, bool ideVariables, QObject *parent)
    : LiteApi::IOption(parent), m_ideVariables(ideVariables), m_liteApp(app), m_widget(new QWidget), ui(new Ui::LiteEnvOption)
{
    ui->setupUi(m_widget);
    ui->variables->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    connect(ui->addButton, &QPushButton::clicked, this, [this] { editVariable(nullptr); });
    connect(ui->editButton, &QPushButton::clicked, this, [this] { editVariable(ui->variables->currentItem()); });
    connect(ui->removeButton, &QPushButton::clicked, this, &LiteEnvOption::removeVariable);
    connect(ui->variables, &QTreeWidget::itemDoubleClicked, this, &LiteEnvOption::editVariable);
    connect(ui->variables, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        ui->editButton->setEnabled(item);
        ui->removeButton->setEnabled(item);
    });
}

LiteEnvOption::~LiteEnvOption()
{
    delete m_widget;
    delete ui;
}

QWidget *LiteEnvOption::widget()
{
    return m_widget;
}

QString LiteEnvOption::name() const
{
    return m_ideVariables ? tr("LiteIDE Environment Variables") : tr("Go Environment Variables");
}

QString LiteEnvOption::mimeType() const
{
    return m_ideVariables ? QStringLiteral("option/ideenvironment") : QStringLiteral("option/liteenv");
}

void LiteEnvOption::load()
{
    m_changes.clear();
    m_variables = EnvironmentSettings::editableDefinitions(m_liteApp);
    refreshRows();
}

void LiteEnvOption::refreshRows()
{
    ui->variables->clear();
    QSet<QString> seen;
    // A legacy file may assign a variable several times with references in between.
    // Display its last assignment and retain the original evaluation order.
    for (qsizetype i = m_variables.size(); i-- > 0;) {
        const auto &variable = m_variables.at(i);
        QString key = variable.name;
#ifdef Q_OS_WIN
        key = key.toUpper();
#endif
        if (EnvironmentSettings::isIdeVariable(key) != m_ideVariables || seen.contains(key)) {
            continue;
        }
        seen.insert(key);
        auto *item = new QTreeWidgetItem({variable.name, variable.value});
        item->setData(0, Qt::UserRole, i);
        ui->variables->insertTopLevelItem(0, item);
    }
    ui->editButton->setEnabled(false);
    ui->removeButton->setEnabled(false);
}

void LiteEnvOption::editVariable(QTreeWidgetItem *item)
{
    const qsizetype index = item ? item->data(0, Qt::UserRole).toLongLong() : -1;
    QDialog dialog(m_widget);
    dialog.setWindowTitle(item ? tr("Edit Variable") : tr("Add Variable"));
    QFormLayout form(&dialog);
    QComboBox name;
    name.setEditable(true);
    if (m_ideVariables) {
        name.addItems({"LITEIDE_TERM", "LITEIDE_TERMARGS", "LITEIDE_EXEC", "LITEIDE_EXECOPT",
                       "LITEIDE_SHELL"});
    } else {
        name.addItems({"GOROOT", "GOPATH", "GOMODCACHE", "GOPROXY", "GOPRIVATE", "GONOPROXY",
                   "GONOSUMDB", "GOBIN", "GOTOOLCHAIN", "GOOS", "GOARCH", "CGO_ENABLED", "PATH"});
    }
    name.setCurrentText(item ? item->text(0) : QString());
    name.setEnabled(!item);
    QLineEdit value(item ? item->text(1) : QString());
    if (!item) {
        const auto environment = LiteApi::getSysEnvironment(m_liteApp);
        connect(&name, &QComboBox::currentTextChanged, &value, [&value, environment](const QString &key) {
            if (!value.isModified()) {
                value.setText(environment.value(key));
            }
        });
    }
    form.addRow(tr("Name"), &name);
    form.addRow(tr("Value"), &value);
    QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form.addRow(&buttons);
    const auto validate = [&] {
        static const QRegularExpression validName(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
        const QString key = name.currentText().trimmed();
        bool available = validName.match(key).hasMatch() && EnvironmentSettings::isIdeVariable(key) == m_ideVariables;
        for (const auto &entry : std::as_const(m_variables)) {
            if (EnvironmentSettings::namesMatch(entry.name, key)) {
                available = false;
                break;
            }
        }
        buttons.button(QDialogButtonBox::Ok)->setEnabled(item || available);
    };
    connect(&name, &QComboBox::currentTextChanged, &dialog, validate);
    connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    validate();
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (item) {
        if (m_variables.at(index).value != value.text()) {
            m_changes.append({m_variables.at(index).name, value.text()});
            m_variables[index].value = value.text();
            m_variables[index].expand = true;
            item->setText(1, value.text());
        }
    } else {
        m_changes.append({name.currentText().trimmed(), value.text()});
        m_variables.append({name.currentText().trimmed(), value.text()});
        refreshRows();
        ui->variables->setCurrentItem(ui->variables->topLevelItem(ui->variables->topLevelItemCount() - 1));
    }
}

void LiteEnvOption::removeVariable()
{
    if (auto *item = ui->variables->currentItem()) {
        const QString name = item->text(0);
        m_changes.append({name, std::nullopt});
        m_variables.removeIf([&](const auto &v) { return EnvironmentSettings::namesMatch(v.name, name); });
        // Removing the item emits rowsRemoved even when the table becomes empty.
        delete item;
        refreshRows();
    }
}

void LiteEnvOption::save()
{
    if (m_changes.isEmpty()) {
        return;
    }
    auto current = EnvironmentSettings::editableDefinitions(m_liteApp);
    for (const auto &change : std::as_const(m_changes)) {
        const auto matches = [&](const auto &v) { return EnvironmentSettings::namesMatch(v.name, change.name); };
        if (!change.value) {
            current.removeIf(matches);
            continue;
        }
        const EnvironmentSettings::Variable variable{change.name, *change.value};
        auto existing = std::find_if(current.rbegin(), current.rend(), matches);
        if (existing == current.rend()) {
            current.append(variable);
        } else {
            *existing = variable;
        }
    }
    EnvironmentSettings::save(m_liteApp, current);
    m_changes.clear();
    if (auto *manager = LiteApi::getEnvManager(m_liteApp)) {
        manager->reloadCurrentEnv();
    }
}
