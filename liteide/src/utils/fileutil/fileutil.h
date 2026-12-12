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
// Module: fileutil.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef FILEUTIL_H
#define FILEUTIL_H

#include <QObject>
#include <QMap>
#include <QIODevice>
#include <QStringList>
#include <QProcessEnvironment>
#include "liteapi/liteapi.h"

struct FileUtil
{
    static QString normalizedFilePath(const QString &path);
    static QString fileIdentity(const QString &path);
    static bool isUnderDirectory(const QString &path, const QString &directory);
    static bool compareFile(const QString &fileName1, const QString &fileName2, bool canonical = true);
    static QString findExecute(const QString &target);
    static QString lookupGoSdkBin(const QString &bin, const QProcessEnvironment &env);
    static QString lookPath(const QString &fileName, const QProcessEnvironment &env);
    static QString lookPathInDir(const QString &fileName,const QString &dir);
    static void openInExplorer(const QString &path);
    static bool hasTrash();
    static bool moveToTrash(const QString &fileName);
};

#endif // FILEUTIL_H
