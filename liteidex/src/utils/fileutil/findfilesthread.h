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
// Module: findfilesthread.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef FINDFILESTHREAD_H
#define FINDFILESTHREAD_H

#include <QThread>
#include <QString>
#include <QStringList>
#include <QSet>

class FindFilesThread : public QThread
{
    Q_OBJECT
public:
    FindFilesThread(const QStringList &folders, const QSet<QString> &extensions,
                    const QSet<QString> &exceptFiles, int maxCount, QObject *parent);
    ~FindFilesThread() override;
protected:
    void run() override;
    void findFolder(const QString &folder, QStringList &batch);
signals:
    void findResult(const QStringList &fileList);
protected:
    QStringList m_folderList;
    QSet<QString> m_exceptFiles;
    QSet<QString> m_extSet;
    QSet<QString> m_processFolderSet;
    int           m_maxFileCount;

};

#endif // FINDFILESTHREAD_H
