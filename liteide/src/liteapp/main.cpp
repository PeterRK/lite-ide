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
// Module: main.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "settingsfile.h"
#include <QApplication>
#include <QTranslator>
#include <QLocale>
#include <QLibraryInfo>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#ifdef Q_OS_MACOS
#include <QFileOpenEvent>
#include <QPointer>
#include <utility>
#endif
#include <QDebug>
#include <QtGlobal>
#include "mainwindow.h"
#include "liteapp.h"
#include "liteapp_global.h"
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

static bool loadAppTranslation(QTranslator &translator, QByteArray &catalog, const QString &locale, const QString &directory)
{
    // Let Qt resolve regional fallbacks, then keep the bytes independent of installation updates.
    QTranslator lookup;
    if (!lookup.load(QStringLiteral("liteide_") + locale, directory))
        return false;
    QFile file(lookup.filePath());
    if (!file.open(QIODevice::ReadOnly))
        return false;
    catalog = file.readAll();
    return translator.load(reinterpret_cast<const uchar *>(catalog.constData()), catalog.size(), directory);
}

#ifdef Q_OS_MACOS
class LiteIDEApplication : public QApplication {
public:
    LiteIDEApplication(int &argc, char **argv) : QApplication(argc, argv) {}

    void setLiteApp(IApplication *app)
    {
        m_liteApp = app;
        for (const auto &filePath : std::as_const(m_pendingFiles)) {
            openFileOrFolder(filePath);
        }
        m_pendingFiles.clear();
    }

    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::FileOpen) {
            const auto filePath = static_cast<QFileOpenEvent *>(event)->file();
            if (filePath.isEmpty()) return QApplication::event(event);
            // Finder may deliver file opens before the first window is ready.
            if (m_liteApp) openFileOrFolder(filePath);
            else m_pendingFiles.append(filePath);
            return true;
        }
        return QApplication::event(event);
    }

private:
    QPointer<IApplication> m_liteApp;
    QStringList m_pendingFiles;

    void openFileOrFolder(const QString &filePath) {
        QFileInfo f(filePath);
        if (!f.exists() || !m_liteApp) return;
        if (f.isFile()) {
            m_liteApp->fileManager()->openEditor(filePath);
        } else if (f.isDir()) {
            m_liteApp->fileManager()->addFolderList(filePath);
        }
    }
};
#endif

#ifdef LITEAPP_LIBRARY
int liteapp_main(int argc, char *argv[])
#else
int main(int argc, char *argv[])
#endif
{
#ifndef LITEAPP_LIBRARY
    #if defined(_MSC_VER) && defined(_DEBUG)
        _CrtSetDbgFlag(_CrtSetDbgFlag(_CRTDBG_REPORT_FLAG) | _CRTDBG_LEAK_CHECK_DF);
    #endif
#endif

#ifdef Q_OS_MACOS
    LiteIDEApplication app(argc, argv);
#else
    QApplication app(argc, argv);
#endif
    QStringList fileList;
    for (const auto &arg : app.arguments().mid(1)) {
        if (!arg.startsWith('-')) fileList.append(arg);
    }

    QByteArray translationCatalog; // The in-memory QTranslator borrows this storage.
    QTranslator translator;
    QTranslator qtTranslator;

    QString resPath = LiteApp::getResoucePath();
    QString locale = QLocale::system().name();
    QString qss;
    {
        const auto &profile = SettingsFile::current();
        QSettings settings(profile.path, QSettings::IniFormat);
        if (profile.reset) {
            settings.clear();
            settings.sync();
        }
        locale = settings.value(LITEAPP_LANGUAGE,locale).toString();
        qss = settings.value(LITEAPP_QSS,"default.qss").toString();
        if (!qss.isEmpty() && !QFileInfo::exists(resPath + "/liteapp/qss/" + qss)) {
            if (qss == "vs-dark-hdpi.qss" || qss == "detroit-future.qss" || qss == "evilworks.qss") {
                qss = qss == "vs-dark-hdpi.qss" ? "vs-dark.qss" : "one-dark.qss";
                settings.setValue(LITEAPP_QSS, qss);
            } else {
                qss = "default.qss";
            }
        }
    }

    if (!locale.isEmpty()) {
        const QString &liteideTrPath = resPath+"/translations";
        if (loadAppTranslation(translator, translationCatalog, locale, liteideTrPath)) {
            const QString qtTrPath = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
            const QLocale qtLocale(locale);
            app.installTranslator(&translator);
            if (qtTranslator.load(qtLocale, QStringLiteral("qt"), QStringLiteral("_"), qtTrPath) ||
                qtTranslator.load(qtLocale, QStringLiteral("qtbase"), QStringLiteral("_"), qtTrPath) ||
                qtTranslator.load(qtLocale, QStringLiteral("qt"), QStringLiteral("_"), liteideTrPath) ||
                qtTranslator.load(qtLocale, QStringLiteral("qtbase"), QStringLiteral("_"), liteideTrPath)) {
                app.installTranslator(&qtTranslator);
            }
            app.setProperty("liteide_locale", locale);
        }
    }
    LiteApp::applyTheme(resPath, qss);

    IApplication *liteApp = LiteApp::NewApplication("default",0);
    if (!liteApp) {
        return 1;
    }

#ifdef Q_OS_MACOS
    app.setLiteApp(liteApp);
#endif

    foreach(QString file, fileList) {
        QFileInfo f(file);
        if (f.isFile()) {
            liteApp->fileManager()->openEditor(file);
        } else if (f.isDir()) {
            liteApp->fileManager()->addFolderList(file);
        }
    }

    int ret = app.exec();
    return ret;
}
