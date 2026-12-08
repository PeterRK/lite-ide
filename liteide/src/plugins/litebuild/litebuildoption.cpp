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
// Module: litebuildoption.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "litebuildoption.h"
#include "litebuild_global.h"
#include "ui_litebuildoption.h"
#include <QFileSystemModel>
#include <QFileInfo>
#include <QDebug>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

LiteBuildOption::LiteBuildOption(LiteApi::IApplication *app,QObject *parent) :
    LiteApi::IOption(parent),
    m_liteApp(app),
    m_widget(new QWidget),
    ui(new Ui::LiteBuildOption)
{
    ui->setupUi(m_widget);
    m_fileModel = new QFileSystemModel(this);
    m_fileModel->setFilter(QDir::Files | QDir::NoDotAndDotDot);
    m_fileModel->setNameFilters({QStringLiteral("*.xml")});
    m_fileModel->setNameFilterDisables(false);
    QString path = m_liteApp->resourcePath()+"/litebuild";
    QModelIndex root = m_fileModel->setRootPath(path);
    ui->fileTreeView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->fileTreeView->setModel(m_fileModel);
    ui->fileTreeView->setRootIndex(root);
    ui->fileTreeView->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    connect(ui->fileTreeView,SIGNAL(doubleClicked(QModelIndex)),this,SLOT(doubleClickedFile(QModelIndex)));
}

LiteBuildOption::~LiteBuildOption()
{
    delete ui;
    delete m_widget;
}

QWidget *LiteBuildOption::widget()
{
    return m_widget;
}

QString LiteBuildOption::name() const
{
    return "LiteBuild";
}

QString LiteBuildOption::mimeType() const
{
    return "option/litebuild";
}

void LiteBuildOption::load()
{
    auto *settings = m_liteApp->settings();
    ui->autoClear->setChecked(settings->value(LITEBUILD_OUTPUTAUTOCLEAR, true).toBool());
    ui->wrap->setChecked(settings->value(LITEBUILD_OUTPUTLINEWRAP, false).toBool());
    ui->autoScroll->setChecked(settings->value(LITEBUILD_OUTPUTAUTOPOSCURSOR, true).toBool());
}

void LiteBuildOption::save()
{
    auto *settings = m_liteApp->settings();
    settings->setValue(LITEBUILD_OUTPUTAUTOCLEAR, ui->autoClear->isChecked());
    settings->setValue(LITEBUILD_OUTPUTLINEWRAP, ui->wrap->isChecked());
    settings->setValue(LITEBUILD_OUTPUTAUTOPOSCURSOR, ui->autoScroll->isChecked());
}

void LiteBuildOption::doubleClickedFile(QModelIndex index)
{
    if (!index.isValid()) {
        return;
    }
    QFileInfo info = m_fileModel->fileInfo(index);
    if (!info.isFile()) {
        return;
    }
    m_liteApp->fileManager()->openEditor(info.filePath());
}
