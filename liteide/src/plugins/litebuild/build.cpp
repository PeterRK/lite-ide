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
// Module: build.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "build.h"
#include <QFile>
#include <QXmlStreamReader>
#include <QCoreApplication>
#include <QHash>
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


Build::Build(QObject *parent)
    : LiteApi::IBuild(parent)
{
}

Build::~Build()
{
    qDeleteAll(m_actionList);
    qDeleteAll(m_configList);
    qDeleteAll(m_customList);
}

QString Build::mimeType() const
{
    return m_mimeType;
}

QString Build::id() const
{
    return m_id;
}

QString Build::work() const
{
    return m_work;
}

QString Build::lock() const
{
    return m_lock;
}

QList<BuildAction*> Build::actionList() const
{
    return m_actionList;
}

QList<BuildConfig*> Build::configList() const
{
    return m_configList;
}

QList<BuildCustom*> Build::customList() const
{
    return m_customList;
}

BuildAction *Build::findAction(const QString &id)
{
    foreach(BuildAction *act, m_actionList) {
        if (act->id() == id) {
            return act;
        }
    }
    return 0;
}

QString Build::actionLabel(const QString &id)
{
    static const QHash<QString, const char *> labels = {
        {"BuildAndRun", QT_TRANSLATE_NOOP("LiteBuild", "Build and Run")},
        {"Build", QT_TRANSLATE_NOOP("LiteBuild", "Build")},
        {"Test", QT_TRANSLATE_NOOP("LiteBuild", "Test")},
        {"RunOptions", QT_TRANSLATE_NOOP("LiteBuild", "Run")},
        {"OtherOptions", QT_TRANSLATE_NOOP("LiteBuild", "Other Actions")},
        {"Run", QT_TRANSLATE_NOOP("LiteBuild", "Run Existing Binary")},
        {"RunTerm", QT_TRANSLATE_NOOP("LiteBuild", "Run in Terminal")},
        {"FileRun", QT_TRANSLATE_NOOP("LiteBuild", "Run Current File")},
        {"BuildAll", QT_TRANSLATE_NOOP("LiteBuild", "Build All Packages")},
        {"Install", QT_TRANSLATE_NOOP("LiteBuild", "Install Package")},
        {"Clean", QT_TRANSLATE_NOOP("LiteBuild", "Clean")},
        {"TestAll", QT_TRANSLATE_NOOP("LiteBuild", "Test All Packages")},
        {"FileTest", QT_TRANSLATE_NOOP("LiteBuild", "Test Current File")},
        {"TestBench", QT_TRANSLATE_NOOP("LiteBuild", "Run Benchmarks")},
        {"TestCover", QT_TRANSLATE_NOOP("LiteBuild", "Test with Coverage")},
        {"GoVet", QT_TRANSLATE_NOOP("LiteBuild", "Run Go Vet")},
        {"GoGenerate", QT_TRANSLATE_NOOP("LiteBuild", "Generate Code")},
        {"Go Module Tidy", QT_TRANSLATE_NOOP("LiteBuild", "Tidy Dependencies")},
        {"Go Module Verify", QT_TRANSLATE_NOOP("LiteBuild", "Verify Dependencies")},
        {"Go Module Graph", QT_TRANSLATE_NOOP("LiteBuild", "Show Module Graph")},
    };
    const char *label = labels.value(id);
    return label ? QCoreApplication::translate("LiteBuild", label) : id;
}

void Build::setType(const QString &mimeType)
{
    m_mimeType = mimeType;
}

void Build::setId(const QString &id)
{
    m_id = id;
}

void Build::setWork(const QString &work)
{
    m_work = work;
}

void Build::setLock(const QString &lock)
{
    m_lock = lock;
}

static QString action_os_name()
{
#ifdef Q_OS_MAC
    return "macosx";
#endif
#ifdef Q_OS_WIN
    return "windows";
#endif
#ifdef Q_OS_LINUX
    return "linux";
#endif
#ifdef Q_OS_FREEBSD
    return "freebsd";
#endif
#ifdef Q_OS_OPENBSD
    return "openbsd";
#endif
#ifdef Q_OS_NETBSD
    return "netbsd";
#endif
    return "unknown-os";
}

void Build::appendAction(BuildAction *act)
{
    for (int i = 0; i < m_actionList.size(); i++) {
        BuildAction *ba = m_actionList[i];
        if (ba->id() == act->id()) {
            if (act->os().contains(action_os_name(),Qt::CaseInsensitive)) {
                m_actionList[i] = act;
                delete ba;
            } else {
                delete act;
            }
            return;
        }
    }
    m_actionList.append(act);
}

void Build::appendConfig(BuildConfig *config)
{
    m_configList.append(config);
}

void Build::appendCustom(BuildCustom *custom)
{
    m_customList.append(custom);
}

bool Build::loadBuild(LiteApi::IBuildManager *manager, const QString &fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly|QIODevice::Text)) {
        return false;
    }
    return Build::loadBuild(manager, &file);
}

static int build_ver = 2;

bool Build::loadBuild(LiteApi::IBuildManager *manager, QIODevice *dev)
{
    QXmlStreamReader reader(dev);
    QXmlStreamAttributes attrs;
    Build *build = 0;
    BuildAction *act = 0;
    BuildConfig *config = 0;
    BuildCustom *custom = 0;
    while (!reader.atEnd()) {
        switch (reader.readNext()) {
        case QXmlStreamReader::StartElement:
            attrs = reader.attributes();
            if (reader.name() == "mime-type" && build == 0) {
                int ver = attrs.value("ver").toString().toInt();
                if (ver >= build_ver) {
                    build = new Build;
                    build->setType(attrs.value("type").toString());
                    build->setId(attrs.value("id").toString());
                    build->setWork(attrs.value("work").toString());
                    build->setLock(attrs.value("lock").toString());
                }
            } else if (reader.name() == "action" && act == 0 && build != 0) {
                if (attrs.value("folder") == "true" || attrs.value("separator") == "true") break;
                act = new BuildAction;
                act->setId(attrs.value("id").toString());
                act->setOs(attrs.value("os").toString());
                act->setPrimary(attrs.value("primary") == "true");
                act->setMenu(attrs.value("menu").toString());
                act->setKey(attrs.value("key").toString());
                act->setCmd(attrs.value("cmd").toString());
                act->setDebug(attrs.value("debug").toString());
                act->setFunc(attrs.value("func").toString());
                act->setArgs(attrs.value("args").toString());
                act->setSave(attrs.value("save").toString());
                act->setOutput(attrs.value("output").toString());
                act->setReadline(attrs.value("readline").toString());
                act->setCodec(attrs.value("codec").toString());
                act->setRegex(attrs.value("regex").toString());
                act->setWork(attrs.value("work").toString());
                act->setKillold(attrs.value("killold").toString());
                act->setNavigate(attrs.value("navigate").toString());
                act->setTakeall(attrs.value("takeall").toString());
                act->setHidden(attrs.value("hidden").toString());
                QString img = attrs.value("img").toString();
                if (!img.isEmpty()) {
                    if (!img.contains(":")) {
                        img = "icon:/litebuild/images/"+img;
                    }
                    act->setImg(img);
                }
                QString task = attrs.value("task").toString();
                if (!task.isEmpty()) {
                    act->setTask(task.split(";",Qt::SkipEmptyParts));
                }
            } else if (reader.name() == "config" && config == 0 && build != 0) {
                config = new BuildConfig;
                config->setId(attrs.value("id").toString());
                config->setName(attrs.value("name").toString());
                config->setValue(attrs.value("value").toString());
            } else if (reader.name() == "custom" && custom == 0 && build != 0) {
                custom = new BuildCustom;
                custom->setId(attrs.value("id").toString());
                custom->setName(attrs.value("name").toString());
                custom->setValue(attrs.value("value").toString());
                if (attrs.hasAttribute("shared-value")) {
                    custom->setSharedValue(attrs.value("shared-value").toString());
                }
                if (attrs.hasAttribute("readonly")) {
                    custom->setReadOnly(attrs.value("readonly").toString());
                }
                if (attrs.hasAttribute("escaped")) {
                    custom->setEscaped(attrs.value("escaped").toString());
                }
            }
            break;
        case QXmlStreamReader::EndElement:
            if (reader.name() == "mime-type") {
                if (build) {
                     manager->addBuild(build);
                }
                build = 0;
            } else if (reader.name() == "action") {
                if (build && act) {
                    build->appendAction(act);
                }
                act = 0;
            } else if (reader.name() == "config") {
                if (build && config) {
                    build->appendConfig(config);
                }
                config = 0;
            } else if (reader.name() == "custom") {
                if (build && custom) {
                    build->appendCustom(custom);
                }
                custom = 0;
            }
            break;
        default:
            break;
        }
    }
    return true;
}
