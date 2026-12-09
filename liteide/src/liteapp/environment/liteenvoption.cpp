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
#include "envmanager.h"
#include "liteenvapi/liteenvapi.h"
#include "ui_liteenvoption.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <algorithm>
#include <utility>

LiteEnvOption::LiteEnvOption(LiteApi::IApplication *app, bool ideVariables, QObject *parent)
    : LiteApi::IOption(parent), m_ideVariables(ideVariables), m_liteApp(app), m_widget(new QWidget), ui(new Ui::LiteEnvOption)
{
    ui->setupUi(m_widget);
    ui->variables->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    ui->variables->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    ui->variables->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    ui->variables->header()->setStretchLastSection(false);
    ui->variables->headerItem()->setTextAlignment(2, Qt::AlignCenter);
    connect(ui->addButton, &QPushButton::clicked, this, [this] { editVariable(nullptr); });
    connect(ui->editButton, &QPushButton::clicked, this, [this] { editVariable(ui->variables->currentItem()); });
    connect(ui->removeButton, &QPushButton::clicked, this, &LiteEnvOption::removeVariable);
    connect(ui->variables, &QTreeWidget::itemDoubleClicked, this, &LiteEnvOption::editVariable);
    connect(ui->variables, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        ui->editButton->setEnabled(item);
        ui->removeButton->setEnabled(item && item->data(0, Qt::UserRole).toLongLong() >= 0);
    });
    if (auto *manager = LiteApi::getEnvManager(m_liteApp)) {
        connect(manager, &LiteApi::IEnvManager::currentEnvChanged, this, [this] {
            if (ui->variables->topLevelItemCount() != 0) {
                refreshRows();
            }
        });
    }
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
    m_variables = EnvironmentSettings::definitions(m_liteApp);
    refreshRows();
}

QStringList LiteEnvOption::suggestedNames() const
{
    if (m_ideVariables) {
        return {"LITEIDE_TERM", "LITEIDE_TERMARGS", "LITEIDE_EXEC", "LITEIDE_EXECOPT", "LITEIDE_SHELL"};
    }
    return {"GOROOT", "GOPATH", "GOBIN", "PATH", "GOMODCACHE", "GOPROXY", "GOPRIVATE", "GONOPROXY",
            "GOSUMDB", "GONOSUMDB", "GOTOOLCHAIN", "GOOS", "GOARCH", "CGO_ENABLED"};
}

QProcessEnvironment LiteEnvOption::effectiveEnvironment() const
{
    if (auto *manager = LiteApi::getEnvManager(m_liteApp)) {
        if (const auto *env = qobject_cast<const Env *>(manager->currentEnv())) {
            return env->settingsEnvironment();
        }
    }
    return QProcessEnvironment::systemEnvironment();
}

void LiteEnvOption::refreshRows()
{
    const auto *selected = ui->variables->currentItem();
    const QString selectedName = selected ? selected->text(0) : QString();
    ui->variables->clear();
    const auto environment = effectiveEnvironment();
    QStringList keys = suggestedNames();
    for (const auto &variable : std::as_const(m_variables)) {
        if (EnvironmentSettings::isIdeVariable(variable.name) == m_ideVariables &&
            std::none_of(keys.cbegin(), keys.cend(), [&](const QString &key) {
                return EnvironmentSettings::namesMatch(key, variable.name);
            })) {
            keys.append(variable.name);
        }
    }
    QTreeWidgetItem *selection = nullptr;
    for (const auto &key : keys) {
        // Show the last assignment without changing expansion order.
        const auto assignment = std::find_if(m_variables.crbegin(), m_variables.crend(), [&](const auto &variable) {
            return EnvironmentSettings::namesMatch(variable.name, key);
        });
        const bool overridden = assignment != m_variables.crend();
        const bool pendingReset = !overridden && std::any_of(m_changes.cbegin(), m_changes.cend(), [&](const auto &change) {
            return !change.value && EnvironmentSettings::namesMatch(change.name, key);
        });
        const QString name = overridden ? assignment->name : key;
        QString value;
        if (overridden) {
            value = assignment->value;
        } else if (!pendingReset) {
            value = environment.value(key);
        }
        auto *item = new QTreeWidgetItem(ui->variables, {name, value, overridden ? QStringLiteral("✓") : QString()});
        item->setTextAlignment(2, Qt::AlignCenter);
        const qsizetype index = overridden ? std::distance(m_variables.cbegin(), assignment.base()) - 1 : -1;
        item->setData(0, Qt::UserRole, qlonglong(index));
        item->setToolTip(1, value);
        if (EnvironmentSettings::namesMatch(name, selectedName)) {
            selection = item;
        }
    }
    ui->variables->setCurrentItem(selection);
    ui->editButton->setEnabled(selection);
    ui->removeButton->setEnabled(selection && selection->data(0, Qt::UserRole).toLongLong() >= 0);
}

void LiteEnvOption::editVariable(QTreeWidgetItem *item)
{
    const bool editing = item != nullptr;
    const qsizetype index = editing ? item->data(0, Qt::UserRole).toLongLong() : -1;
    QDialog dialog(m_widget);
    dialog.setWindowTitle(item ? tr("Edit Variable") : tr("Add Variable"));
    QFormLayout form(&dialog);
    QComboBox name;
    name.setEditable(true);
    name.addItems(suggestedNames());
    name.setCurrentText(item ? item->text(0) : QString());
    name.setEnabled(!item);
    QLineEdit value(item ? item->text(1) : QString());
    if (!item) {
        const auto environment = effectiveEnvironment();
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
        const QString key = name.currentText().trimmed();
        bool available = EnvironmentSettings::isValidName(key) && EnvironmentSettings::isIdeVariable(key) == m_ideVariables;
        for (const auto &entry : std::as_const(m_variables)) {
            if (EnvironmentSettings::namesMatch(entry.name, key)) {
                available = false;
                break;
            }
        }
        buttons.button(QDialogButtonBox::Ok)->setEnabled(editing || available);
    };
    connect(&name, &QComboBox::currentTextChanged, &dialog, validate);
    connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    validate();
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const QString key = name.currentText().trimmed();
    if (index >= 0) {
        if (m_variables.at(index).value != value.text()) {
            m_changes.append({key, value.text()});
            m_variables[index] = {key, value.text()};
            refreshRows();
            emit variablesChanged();
        }
    } else {
        m_changes.append({key, value.text()});
        m_variables.append({key, value.text()});
        refreshRows();
        const auto matches = ui->variables->findItems(key, Qt::MatchExactly);
        if (!matches.isEmpty()) {
            ui->variables->setCurrentItem(matches.first());
        }
        emit variablesChanged();
    }
}

void LiteEnvOption::removeVariable()
{
    if (auto *item = ui->variables->currentItem()) {
        if (item->data(0, Qt::UserRole).toLongLong() < 0) {
            return;
        }
        const QString name = item->text(0);
        m_changes.append({name, std::nullopt});
        m_variables.removeIf([&](const auto &v) { return EnvironmentSettings::namesMatch(v.name, name); });
        refreshRows();
        emit variablesChanged();
    }
}

void LiteEnvOption::save()
{
    if (m_changes.isEmpty()) {
        return;
    }
    auto current = EnvironmentSettings::definitions(m_liteApp);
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
    m_variables = current;
    m_changes.clear();
    if (auto *manager = LiteApi::getEnvManager(m_liteApp)) {
        manager->reloadCurrentEnv();
    }
    refreshRows();
}
