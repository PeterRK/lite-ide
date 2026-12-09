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
// Module: liteenvoption.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef LITEENVOPTION_H
#define LITEENVOPTION_H

#include "liteapi/liteapi.h"
#include "environmentsettings.h"
#include <optional>

class QProcessEnvironment;
class QTreeWidgetItem;

namespace Ui {
    class LiteEnvOption;
}

class LiteEnvOption : public LiteApi::IOption
{
    Q_OBJECT

public:
    explicit LiteEnvOption(LiteApi::IApplication *app, bool ideVariables, QObject *parent = 0);
    ~LiteEnvOption();
    virtual QWidget *widget();
    virtual QString name() const;
    virtual QString mimeType() const;
    virtual void load();
    virtual void save();
signals:
    void variablesChanged();
private:
    QStringList suggestedNames() const;
    QProcessEnvironment effectiveEnvironment() const;
    void editVariable(QTreeWidgetItem *item);
    void removeVariable();
    void refreshRows();
    bool m_ideVariables;
    struct Change {
        QString name;
        std::optional<QString> value;
    };
    QList<Change> m_changes;
    QList<EnvironmentSettings::Variable> m_variables;
    LiteApi::IApplication   *m_liteApp;
    QWidget           *m_widget;
    Ui::LiteEnvOption *ui;
};

#endif // LITEENVOPTION_H
