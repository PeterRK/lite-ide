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
// Module: dlvdebuggeroption.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "dlvdebuggeroption.h"
#include "ui_dlvdebuggeroption.h"
#include "dlvdebugger_global.h"
#include "liteenvapi/gotoolinstaller.h"
#include "liteenvapi/liteenvapi.h"

#include <QFileDialog>
#include <QPointer>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

DlvDebuggerOption::DlvDebuggerOption(LiteApi::IApplication *app,QObject *parent) :
    LiteApi::IOption(parent),
    m_liteApp(app),
    m_widget(new QWidget),
    ui(new Ui::DlvDebuggerOption)
{
    ui->setupUi(m_widget);
    connect(ui->browseExecutableButton, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(m_widget, tr("Delve executable"), ui->executablePath->text());
        if (!path.isEmpty()) {
            ui->executablePath->setText(QDir::toNativeSeparators(path));
        }
    });
    connect(ui->executablePath, &QLineEdit::textChanged, this, &DlvDebuggerOption::updateExecutableStatus);
    connect(ui->installButton, &QPushButton::clicked, this, [this] {
        if (!ui->executablePath->text().trimmed().isEmpty() ||
            !LiteApi::goToolPath(m_liteApp, QStringLiteral("dlv")).isEmpty()) {
            return;
        }
        const auto environment = LiteApi::getGoEnvironment(m_liteApp);
        if (!LiteApi::findGoTool(QStringLiteral("dlv"), environment).isEmpty()) {
            updateExecutableStatus();
            return;
        }
        LiteApi::installGoTool(m_liteApp, QStringLiteral("dlv"),
                              QStringLiteral("github.com/go-delve/delve/cmd/dlv"),
                              [self = QPointer<DlvDebuggerOption>(this)] {
                                  if (self) {
                                      self->updateExecutableStatus();
                                  }
                              }, QStringLiteral("github.com/go-delve/delve@latest"));
    });
    connect(LiteApi::getEnvManager(app), &LiteApi::IEnvManager::currentEnvChanged,
            this, &DlvDebuggerOption::updateExecutableStatus);
}

DlvDebuggerOption::~DlvDebuggerOption()
{
    delete m_widget;
    delete ui;
}

QWidget *DlvDebuggerOption::widget()
{
    return m_widget;
}

QString DlvDebuggerOption::name() const
{
    return "DlvDebugger";
}

QString DlvDebuggerOption::mimeType() const
{
    return OPTION_DLVDEBUGGER;
}

void DlvDebuggerOption::load()
{
    ui->executablePath->setText(QDir::toNativeSeparators(LiteApi::goToolPath(m_liteApp, QStringLiteral("dlv"))));
    updateExecutableStatus();
    ui->flagsLineEdit->setText(m_liteApp->settings()->value(DLVDEBUGGER_EXTFLAGS,"").toString());
    int id = m_liteApp->settings()->value(DLVDEBUGGER_ASMSYNTAX,1).toInt();
    if (id >= 0 && id < ui->buttonGroup->buttons().size()) {
        ui->buttonGroup->buttons().at(id)->setChecked(true);
    }
}

void DlvDebuggerOption::save()
{
    LiteApi::setGoToolPath(m_liteApp, QStringLiteral("dlv"), QDir::fromNativeSeparators(ui->executablePath->text().trimmed()));
    updateExecutableStatus();
    m_liteApp->settings()->setValue(DLVDEBUGGER_EXTFLAGS,ui->flagsLineEdit->text());
    int size = ui->buttonGroup->buttons().size();
    for (int i = 0; i < size; i++) {
        if (ui->buttonGroup->buttons().at(i)->isChecked()) {
            m_liteApp->settings()->setValue(DLVDEBUGGER_ASMSYNTAX,i);
            break;
        }
    }
}

void DlvDebuggerOption::updateExecutableStatus()
{
    const QString path = QDir::fromNativeSeparators(ui->executablePath->text().trimmed());
    const QString tool = QStringLiteral("dlv");
    const bool unavailable = LiteApi::findGoTool(tool, LiteApi::getGoEnvironment(m_liteApp), path).isEmpty();
    const bool install = unavailable && path.isEmpty() && LiteApi::goToolPath(m_liteApp, tool).isEmpty();
    if (unavailable) {
        if (install) {
            ui->executableStatus->setText(tr("Delve was not found. Choose an executable or install Delve."));
        } else if (path.isEmpty()) {
            ui->executableStatus->setText(tr("Apply the empty path to enable automatic detection and installation."));
        } else {
            ui->executableStatus->setText(tr("The configured Delve executable is unavailable. Choose an executable file or clear the path."));
        }
    }
    ui->executableStatus->setVisible(unavailable);
    ui->installButton->setVisible(install);
}
