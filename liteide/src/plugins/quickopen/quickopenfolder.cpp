/**************************************************************************
** This file is part of LiteIDE
**
** Copyright (c) 2011-2018 LiteIDE. All rights reserved.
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
// Module: quickopenfolder.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "quickopenfolder.h"
#include "quickopen_global.h"
#include <QStandardItemModel>
#include <QStandardItem>
#include <QSortFilterProxyModel>
#include <QDir>
#include <QFileInfo>
#include <QTimer>
#include <QApplication>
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

QuickOpenFolder::QuickOpenFolder(LiteApi::IApplication *app, QObject *parent)
    : LiteApi::IQuickOpenFolder(parent), m_liteApp(app)
{
    m_model = new QStandardItemModel(this);
    m_proxyModel = new QSortFilterProxyModel(this);
    m_proxyModel->setSourceModel(m_model);
    m_matchCase = Qt::CaseInsensitive;
    m_maxCount = 100000;
}

QString QuickOpenFolder::id() const
{
    return "quickopen/folder";
}

QString QuickOpenFolder::info() const
{
    return tr("Browser Folder");
}

QString QuickOpenFolder::placeholderText() const
{
    return m_placeholderText;
}

void QuickOpenFolder::activate()
{
}

QAbstractItemModel *QuickOpenFolder::model() const
{
    return m_proxyModel;
}

QModelIndex QuickOpenFolder::rootIndex() const
{
    return QModelIndex();
}

void QuickOpenFolder::updateModel()
{
    cancel();

    m_maxCount = m_liteApp->settings()->value(QUICKOPEN_FOLDER_MAXCOUNT,100000).toInt();
    m_matchCase = m_liteApp->settings()->value(QUICKOPNE_FOLDER_MATCHCASE,false).toBool() ? Qt::CaseSensitive : Qt::CaseInsensitive;

    m_model->clear();
    m_proxyModel->setFilterFixedString("");
    m_proxyModel->setFilterKeyColumn(2);
    m_proxyModel->setFilterCaseSensitivity(m_matchCase);

    startFindThread();
}

void QuickOpenFolder::startFindThread()
{
    QSet<QString> extSet;
    foreach(LiteApi::IMimeType* type, m_liteApp->mimeTypeManager()->mimeTypeList()) {
        foreach (QString ext, type->allPatterns()) {
            if (ext.startsWith(".")) {
                extSet << ext.mid(1);
            } else if (ext.startsWith("*.")) {
                extSet << ext.mid(2);
            }
        }
    }

    QStringList folderList;
    folderList << m_folder;
    m_thread = new FindFilesThread(folderList, extSet, {}, m_maxCount, this);
    const auto scan = m_thread;
    connect(scan, &FindFilesThread::findResult, this, [this, scan](const QStringList &results) {
        if (scan && scan == m_thread) {
            findResult(results);
        }
    });
    connect(scan, &QThread::finished, scan, &QObject::deleteLater);
    scan->start();
}

void QuickOpenFolder::findResult(const QStringList &fileList)
{
    foreach (QString filePath, fileList) {
        m_model->appendRow(QList<QStandardItem*>() << new QStandardItem(QFileInfo(filePath).fileName()) << new QStandardItem(filePath));
    }
}

QModelIndex QuickOpenFolder::filterChanged(const QString &text)
{
    m_proxyModel->setFilterFixedString(text);

    for(int i = 0; i < m_proxyModel->rowCount(); i++) {
        QModelIndex index = m_proxyModel->index(i,0);
        QString name = index.data().toString();
        if (name.startsWith(text,m_matchCase)) {
            return index;
        }
    }
    if (m_proxyModel->rowCount() > 0)
        return m_proxyModel->index(0,0);
    return QModelIndex();
}

void QuickOpenFolder::indexChanged(const QModelIndex &/*index*/)
{
}

bool QuickOpenFolder::selected(const QString &/*text*/, const QModelIndex &index)
{
    if (!index.isValid()) {
        return false;
    }
    QString filePath = m_proxyModel->index(index.row(),1).data().toString();
    if (!m_liteApp->fileManager()->openFile(filePath)) {
        return false;
    }
    return true;
}

void QuickOpenFolder::cancel()
{
    if (m_thread) {
        m_thread->requestInterruption();
        m_thread.clear();
    }
}

void QuickOpenFolder::setFolder(const QString &folder)
{
    m_folder = folder;
}

void QuickOpenFolder::setPlaceholderText(const QString &text)
{
    m_placeholderText = text;
}
