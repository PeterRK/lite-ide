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
// Module: buildconfigoption.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef BUILDCONFIGOPTION_H
#define BUILDCONFIGOPTION_H

#include "liteapi/liteapi.h"

namespace Ui {
    class BuildConfigOption;
}

class LiteBuild;
class QStandardItemModel;

class BuildConfigOption : public LiteApi::IOption
{
    Q_OBJECT
public:
    BuildConfigOption(LiteApi::IApplication *app, LiteBuild *build, QObject *parent);
    ~BuildConfigOption() override;
    QWidget *widget() override { return m_widget; }
    QString name() const override;
    QString mimeType() const override;
    void load() override;
    void save() override;

private:
    void resetParameters();
    void showAdvancedParameters(bool show);

    LiteApi::IApplication *m_liteApp;
    LiteBuild *m_build;
    QWidget *m_widget;
    Ui::BuildConfigOption *ui;
    QString m_buildPath;
    QStandardItemModel *m_customModel;
};

#endif // BUILDCONFIGOPTION_H
