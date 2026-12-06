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
// Module: quickopenfiles.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "quickopenfiles.h"
#include "quickopen_global.h"
#include <QStandardItemModel>
#include <QStandardItem>
#include <QSortFilterProxyModel>
#include <QDir>
#include <QFileInfo>
#include <QTimer>
#include <QApplication>
#include <QDebug>
#include <algorithm>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

QuickOpenFiles::QuickOpenFiles(LiteApi::IApplication *app, QObject *parent)
    : LiteApi::IQuickOpen(parent), m_liteApp(app)
{
    m_model = new QStandardItemModel(this);
    m_filesModel = new QStandardItemModel(this);
    m_proxyModel = new QSortFilterProxyModel(this);
    m_proxyModel->setSourceModel(m_model);
    m_matchCase = Qt::CaseInsensitive;
    m_maxCount = 10000;
}

QString QuickOpenFiles::id() const
{
    return "quickopen/files";
}

QString QuickOpenFiles::info() const
{
    return tr("Go to File");
}

QString QuickOpenFiles::placeholderText() const
{
    return tr("Type '?' to get help on the actions you can take from here");
}

void QuickOpenFiles::activate()
{
}

QAbstractItemModel *QuickOpenFiles::model() const
{
    return m_proxyModel;
}

QModelIndex QuickOpenFiles::rootIndex() const
{
    return QModelIndex();
}

void QuickOpenFiles::updateModel()
{
    cancel();

    m_maxCount = m_liteApp->settings()->value(QUICKOPEN_FILES_MAXCOUNT,10000).toInt();
    m_matchCase = m_liteApp->settings()->value(QUICKOPNE_FILES_MATCHCASE,false).toBool() ? Qt::CaseSensitive : Qt::CaseInsensitive;

    m_model->clear();
    m_filesModel->clear();
    m_proxyModel->setSourceModel(m_model);
    m_proxyModel->setFilterFixedString("");
    m_proxyModel->setFilterKeyColumn(2);
    m_proxyModel->setFilterCaseSensitivity(m_matchCase);

    m_editors.clear();
    QList<QPair<QString, QString>> documents;
    for (auto *editor : m_liteApp->editorManager()->editorList()) {
        const QString path = editor->filePath();
        if (!path.isEmpty()) {
            documents.append({editor->name(), path});
            m_editors.append(path);
        }
    }
    std::sort(documents.begin(), documents.end());
    for (const auto &[name, path] : documents) {
        m_model->appendRow({new QStandardItem("*"), new QStandardItem(name), new QStandardItem(path)});
        m_filesModel->appendRow({new QStandardItem("*"), new QStandardItem(name), new QStandardItem(path)});
    }
}

void QuickOpenFiles::startFindThread()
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

    const QSet<QString> editorSet(m_editors.begin(), m_editors.end());

    QStringList folderList;
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (editor && !editor->filePath().isEmpty()) {
        folderList << QFileInfo(editor->filePath()).path();
    }
    folderList << m_liteApp->fileManager()->folderList();

    m_scanStarted = true;
    m_thread = new FindFilesThread(folderList, extSet, editorSet, m_maxCount, this);
    const auto scan = m_thread;
    connect(scan, &FindFilesThread::findResult, this, [this, scan](const QStringList &results) {
        if (scan && scan == m_thread) {
            findResult(results);
        }
    });
    connect(scan, &QThread::finished, scan, &QObject::deleteLater);
    scan->start();
}

void QuickOpenFiles::findResult(const QStringList &fileList)
{
    for (const QString &filePath : fileList) {
        if (m_directFile.isValid() && m_directFile.data().toString() == filePath) {
            // Keep the existing row as a project result when the scan reaches it.
            m_directFile = QModelIndex();
            continue;
        }
        m_filesModel->appendRow({new QStandardItem("f"), new QStandardItem(QFileInfo(filePath).fileName()), new QStandardItem(filePath)});
    }
}

QModelIndex QuickOpenFiles::filterChanged(const QString &text)
{
    if (m_directFile.isValid()) {
        m_filesModel->removeRow(m_directFile.row());
    }
    m_proxyModel->setFilterFixedString(text);
    if (text.size() >= 3) {
        if (!m_scanStarted) {
            startFindThread();
        }
        m_proxyModel->setSourceModel(m_filesModel);
    } else {
        if (m_thread) {
            cancel();
            const int opened = m_model->rowCount();
            m_filesModel->removeRows(opened, m_filesModel->rowCount() - opened);
        }
        m_proxyModel->setSourceModel(m_model);
    }

    for(int i = 0; i < m_proxyModel->rowCount(); i++) {
        QModelIndex index = m_proxyModel->index(i,1);
        QString name = index.data().toString();
        if (name.startsWith(text,m_matchCase)) {
            return index;
        }
    }
    if (m_proxyModel->rowCount() > 0)
        return m_proxyModel->index(0,0);
    QFileInfo file(text);
    if (text.size() >= 3 && file.isFile()) {
        auto *path = new QStandardItem(file.filePath());
        m_filesModel->appendRow({new QStandardItem("f"), new QStandardItem(file.fileName()), path});
        m_directFile = path->index();
        return m_proxyModel->index(0,0);
    }
    return QModelIndex();
}

void QuickOpenFiles::indexChanged(const QModelIndex &/*index*/)
{
}

bool QuickOpenFiles::selected(const QString &/*text*/, const QModelIndex &index)
{
    if (!index.isValid()) {
        return false;
    }
    QString filePath = m_proxyModel->index(index.row(),2).data().toString();
    if (!m_liteApp->fileManager()->openFile(filePath)) {
        return false;
    }
    return true;
}

void QuickOpenFiles::cancel()
{
    if (m_thread) {
        m_thread->requestInterruption();
        m_thread.clear();
    }
    m_scanStarted = false;
}
