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
// Module: aboutdialog.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "aboutdialog.h"
#include "ui_aboutdialog.h"
#include <QFile>
#include <QSysInfo>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

static QString licenseText(const QString &resource)
{
    QFile file(resource);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
}

AboutDialog::AboutDialog(LiteApi::IApplication *app,QWidget *parent) :
    QDialog(parent),
    ui(new Ui::AboutDialog)
{
    ui->setupUi(this);
    ui->productNameLabel->setText(app->ideName());
    ui->verLabel->setText(app->ideVersion());
    ui->qtVerLabel->setText(tr("Qt %1 (%2)").arg(QString::fromLatin1(qVersion()), QSysInfo::buildCpuArchitecture()));
    ui->upstreamCreditLabel->setText(
        tr("Based on %1, created by visualfc. Thanks to the upstream developers, translators, and contributors.")
            .arg(QStringLiteral("<a href=\"https://github.com/visualfc/liteide\">LiteIDE X</a>")));
    ui->licenseBrowser->setPlainText(
        QStringLiteral("Copyright (c) 2011-2022 LiteIDE. All rights reserved.\n\n") +
        licenseText(QStringLiteral(":/licenses/LICENSE.LGPL")) + QStringLiteral("\n\n") +
        licenseText(QStringLiteral(":/licenses/LGPL_EXCEPTION.TXT")));
}

AboutDialog::~AboutDialog()
{
    delete ui;
}
