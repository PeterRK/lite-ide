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
// Module: fileutil.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "fileutil.h"
#include <QFile>
#include <QSet>
#include <QFileInfo>
#include <QDir>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QDesktopServices>


#ifdef WIN32
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shellapi.h>
#endif

//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end


QString FileUtil::normalizedFilePath(const QString &path)
{
    const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
#ifdef Q_OS_WIN
    if (!clean.isEmpty()) {
        // gopls validates each directory component against its long, on-disk spelling.
        // The short/long round trip also restores case without resolving junctions.
        const QFileInfo info(clean);
        const bool exists = info.exists();
        const auto native = QDir::toNativeSeparators(exists ? clean : info.path()).toStdWString();
        auto convert = [](auto function, const std::wstring &name) -> std::wstring {
            const DWORD size = function(name.c_str(), nullptr, 0);
            if (!size) return {};
            std::wstring buffer(size, L'\0');
            const DWORD length = function(name.c_str(), buffer.data(), size);
            if (!length || length >= size) return {};
            buffer.resize(length);
            return buffer;
        };
        const auto shortName = convert(GetShortPathNameW, native);
        const auto longName = convert(GetLongPathNameW, shortName.empty() ? native : shortName);
        if (!longName.empty()) {
            const QString resolved = QDir::fromNativeSeparators(QString::fromStdWString(longName));
            return exists ? resolved : QDir(resolved).filePath(info.fileName());
        }
    }
#endif
    return clean;
}

QString FileUtil::fileIdentity(const QString &path)
{
    if (path.isEmpty()) {
        return {};
    }
    // canonicalFilePath() is empty for a new file. Resolve dangling links and
    // the nearest existing ancestor before appending the missing components.
    QFileInfo info(path);
    QStringList missing;
    QSet<QString> links;
    QString canonical;
    while ((canonical = info.canonicalFilePath()).isEmpty()) {
        if (info.isSymbolicLink()) {
            const auto link = info.absoluteFilePath();
            if (links.contains(link)) break;
            links.insert(link);
            info.setFile(info.symLinkTarget());
        } else {
            const auto parent = info.absolutePath();
            if (parent == info.absoluteFilePath()) break;
            missing.prepend(info.fileName());
            info.setFile(parent);
        }
    }
    if (canonical.isEmpty()) canonical = info.absoluteFilePath();
    if (!missing.isEmpty()) canonical = QDir(canonical).filePath(missing.join('/'));
    QString resolved = normalizedFilePath(canonical);
#ifdef Q_OS_WIN
    resolved = resolved.toCaseFolded();
#endif
    return resolved;
}

bool FileUtil::isUnderDirectory(const QString &path, const QString &directory)
{
    if (directory.isEmpty() || path.isEmpty()) return false;
    QString root = fileIdentity(directory);
    if (!root.endsWith('/')) root += '/';
    return fileIdentity(path).startsWith(root);
}

bool FileUtil::compareFile(const QString &fileName1, const QString &fileName2, bool canonical)
{
    if (fileName1.isEmpty() || fileName2.isEmpty()) {
        return false;
    }
    if (canonical) {
        return fileIdentity(fileName1) == fileIdentity(fileName2);
    }
    return QFileInfo(fileName1).filePath() == QFileInfo(fileName2).filePath();
}

namespace {

QStringList executableSuffixes(const QProcessEnvironment &env)
{
    QStringList suffixes;
#ifdef Q_OS_WIN
    for (QString ext : env.value("PATHEXT").split(';', Qt::SkipEmptyParts)) {
        if (!ext.startsWith('.')) ext.prepend('.');
        suffixes.append(ext.toLower());
    }
    suffixes << ".exe" << ".bat" << ".cmd";
    suffixes.removeDuplicates();
#else
    Q_UNUSED(env);
#endif
    return suffixes;
}

QString executableAt(const QString &path, const QStringList &suffixes)
{
    const QFileInfo info(path);
    if (suffixes.isEmpty()) {
        return info.isFile() && info.isExecutable() ? info.canonicalFilePath() : QString();
    }
    if (suffixes.contains('.' + info.suffix(), Qt::CaseInsensitive) && info.isFile()) {
        return info.absoluteFilePath();
    }
    for (const QString &suffix : suffixes) {
        const QFileInfo candidate(path + suffix);
        if (candidate.isFile()) return candidate.absoluteFilePath();
    }
    return {};
}

QStringList pathDirectories(const QProcessEnvironment &env)
{
    QStringList dirs;
    const QStringList entries = env.value("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
    for (QString dir : entries) {
        dir = dir.trimmed();
#ifdef Q_OS_WIN
        // cmd.exe accepts quoted PATH entries; keep supporting them when the
        // environment comes from a shell or a user's variable override.
        if (dir.size() > 2 && dir.startsWith('"') && dir.endsWith('"')) {
            dir = dir.mid(1, dir.size() - 2);
        }
#endif
        if (!dir.isEmpty()) dirs.append(dir);
    }
    return dirs;
}

} // namespace

QString FileUtil::lookPath(const QString &file, const QProcessEnvironment &env)
{
    if (file.isEmpty()) return {};
    const auto suffixes = executableSuffixes(env);
    const QString name = QDir::fromNativeSeparators(file);
    if (name.contains('/')) return executableAt(name, suffixes);

    const auto dirs = pathDirectories(env);
    for (const QString &dir : dirs) {
        const QString found = executableAt(QDir(dir).filePath(name), suffixes);
        if (!found.isEmpty()) return found;
    }
    // Let Qt's platform lookup handle Windows search details too (PATHEXT
    // normalization, 8.3 paths and executable suffix handling). Some Windows
    // PATH entries are not found by a naive file existence loop alone.
    const QString platformFound = QStandardPaths::findExecutable(name, dirs);
    if (!platformFound.isEmpty()) return platformFound;
    return {};
}

QString FileUtil::lookPathInDir(const QString &file, const QString &dir)
{
    if (file.isEmpty()) return {};
    const QString name = QDir::fromNativeSeparators(file);
    const QString path = QDir::isAbsolutePath(name) ? name : QDir(dir).filePath(name);
#ifdef Q_OS_WIN
    return executableAt(path, executableSuffixes(QProcessEnvironment::systemEnvironment()));
#else
    return executableAt(path, {});
#endif
}

QString FileUtil::findExecute(const QString &target)
{
    QStringList targetList;
#ifdef Q_OS_WIN
    targetList << target+".exe";
#endif
    targetList << target;
    foreach (QString fileName, targetList) {
        if (QFile::exists(fileName)) {
            QFileInfo info(fileName);
            if (info.isFile() && info.isExecutable()) {
                return info.canonicalFilePath();
            }
        }
    }
    return QString();
}

QString FileUtil::lookupGoSdkBin(const QString &bin, const QProcessEnvironment &env)
{
    if (QDir::fromNativeSeparators(bin).contains('/')) return lookPath(bin, env);
    const QString goroot = env.value("GOROOT");
    if (!goroot.isEmpty()) {
        const QString tool = lookPathInDir(bin, QDir(goroot).filePath("bin"));
        if (!tool.isEmpty()) {
            return tool;
        }
    }
    return lookPath(bin, env);
}

#ifdef Q_OS_WIN
static bool shellOpenFolder(const QString &path)
{
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(initialized)) {
        return false;
    }

    const auto nativePath = QDir::toNativeSeparators(path).toStdWString();
    bool opened = false;
    if (auto *item = ILCreateFromPathW(nativePath.c_str())) {
        opened = SUCCEEDED(SHOpenFolderAndSelectItems(item, 0, nullptr, 0));
        CoTaskMemFree(item);
    }

    CoUninitialize();
    return opened;
}
#endif

void FileUtil::openInExplorer(const QString &path)
{
#ifdef Q_OS_WIN
    if (shellOpenFolder(path)) {
        return;
    }
    const QString explorer = FileUtil::lookPath("explorer.exe", QProcessEnvironment::systemEnvironment());
    if (!explorer.isEmpty()) {
        QStringList param;
        if (!QFileInfo(path).isDir())
            param += QLatin1String("/select,");
        param += QDir::toNativeSeparators(path);
        QProcess::startDetached(explorer, param);
        return;
    }
#endif
#ifdef Q_OS_MACOS
    if (QProcess::startDetached("/usr/bin/open", {"-R", QFileInfo(path).absoluteFilePath()})) {
        return;
    }
#endif
    QFileInfo info(path);
    if (info.isDir()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(info.filePath()));
    } else {
        QDesktopServices::openUrl(QUrl::fromLocalFile(info.path()));
    }
}

bool FileUtil::hasTrash()
{
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
    return true;
#else
    return false;
#endif
}

bool FileUtil::moveToTrash(const QString &fileName)
{
    return hasTrash() && QFile::moveToTrash(fileName);
}
