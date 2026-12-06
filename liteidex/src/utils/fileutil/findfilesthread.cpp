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
// Module: findfilesthread.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "findfilesthread.h"
#include <QDirIterator>
#include <QFileInfo>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

FindFilesThread::FindFilesThread(const QStringList &folders, const QSet<QString> &extensions,
                                 const QSet<QString> &exceptFiles, int maxCount, QObject *parent)
    : QThread(parent), m_folderList(folders), m_exceptFiles(exceptFiles),
      m_extSet(extensions), m_maxFileCount(maxCount)
{
}

FindFilesThread::~FindFilesThread()
{
    requestInterruption();
    wait();
}

void FindFilesThread::run()
{
    QStringList batch;
    for (const QString &folder : std::as_const(m_folderList)) {
        findFolder(folder, batch);
    }
    if (!batch.isEmpty() && !isInterruptionRequested()) {
        emit findResult(batch);
    }
}

void FindFilesThread::findFolder(const QString &folder, QStringList &batch)
{
    if (isInterruptionRequested() || m_maxFileCount <= 0) {
        return;
    }
    const QString canonicalPath = QFileInfo(folder).canonicalFilePath();
    if (canonicalPath.isEmpty() || m_processFolderSet.contains(canonicalPath)) {
        return;
    }
    m_processFolderSet.insert(canonicalPath);
    QDirIterator entries(folder, QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot);
    while (!isInterruptionRequested() && m_maxFileCount > 0 && entries.hasNext()) {
        entries.next();
        const QFileInfo info = entries.fileInfo();
        const QString path = info.filePath();
        if (info.isDir()) {
            findFolder(path, batch);
        } else if (info.isFile() && m_extSet.contains(info.suffix()) && !m_exceptFiles.contains(path)) {
            batch.append(path);
            --m_maxFileCount;
            if (batch.size() == 10) {
                emit findResult(batch);
                batch.clear();
            }
        }
    }
}
