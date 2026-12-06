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
// Module: liteenvapi.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef LITEENVAPI_H
#define LITEENVAPI_H

#include "liteapi/liteapi.h"
#include <QProcessEnvironment>
#include <QProcess>
#include <QDir>
#include <QDebug>
#include <QStandardPaths>

namespace LiteApi {

inline constexpr char ENVIRONMENT_VARIABLES[] = "liteide/environmentVariables";

class IEnv : public QObject
{
    Q_OBJECT
public:
    IEnv(QObject *parent = 0): QObject(parent) {}
    virtual ~IEnv() {}
    virtual QMap<QString,QString> goEnvMap() const = 0;
    virtual QProcessEnvironment& environment() = 0;
    virtual void reload() = 0;
signals:
    void goenvError(const QString &message);
    void goenvChanged();
};

class IEnvManager : public IManager
{
    Q_OBJECT
public:
    IEnvManager(QObject *parent = 0) : IManager(parent) {}
    virtual IEnv *currentEnv() const = 0;
    virtual QProcessEnvironment currentEnvironment() const = 0;
    virtual void reloadCurrentEnv() = 0;
signals:
    void currentEnvChanged(LiteApi::IEnv*);
};

class IGoEnvManger: public IManager
{
    Q_OBJECT
public:
    IGoEnvManger(QObject *parent = 0) : IManager(parent) {}
    virtual QString gocmd() const = 0;
    virtual QString gotools() const = 0;
    virtual QString GOROOT() const = 0;
    virtual QStringList GOPATH() const = 0;
    virtual QProcessEnvironment environment() const = 0;
    virtual QProcessEnvironment customEnvironment(const QString &buildFilePath, QString *pCustomBuildPath = 0) const = 0;
    virtual QStringList customGOPATH(const QString &buildPath, QString *pCustomBuildPath = 0) const = 0;
    virtual QString findRealCustomBuildPath(const QString &buildPath) const = 0;
    virtual bool hasCustomGOPATH(const QString &buildPath) const = 0;
    virtual void updateGoEnv() = 0;
    virtual void updateCustomGOPATH(const QString &buildPath) = 0;
signals:
    void globalGOPATHChanged();
    void customGOPATHChanged(const QString &buildPath);
};

inline IEnvManager *getEnvManager(LiteApi::IApplication* app)
{
    return LiteApi::findExtensionObject<IEnvManager*>(app,"LiteApi.IEnvManager");
}

inline IGoEnvManger *getGoEnvManager(LiteApi::IApplication *app)
{
    return LiteApi::findExtensionObject<IGoEnvManger*>(app,"LiteApi.IGoEnvManger");
}

inline QProcessEnvironment getCurrentEnvironment(LiteApi::IApplication *app)
{
    QProcessEnvironment e;
    IEnvManager *env = getEnvManager(app);
    if (env) {
        e = env->currentEnvironment();
    } else {
        e = QProcessEnvironment::systemEnvironment();
    }
#ifdef Q_OS_WIN
    QString sep = ";";
#else
    QString sep = ":";
#endif
    QStringList pathList;
    foreach (QString path, e.value("PATH").split(sep,qtSkipEmptyParts)) {
        pathList.append(QDir::toNativeSeparators(path));
    }
    pathList.append(app->applicationPath());
    pathList.removeDuplicates();
    e.insert("PATH",pathList.join(sep));
    return e;
}

inline QString goToolchainQueryExecutable(IApplication *app, const QProcessEnvironment &env)
{
    const QString goroot = env.value("GOROOT");
#ifdef Q_OS_WIN
    const QString goExecutable = QStringLiteral("go.exe");
#else
    const QString goExecutable = QStringLiteral("go");
#endif
    QString go;
    if (!goroot.isEmpty()) {
        const auto sdkGo = QDir(goroot).filePath("bin/" + goExecutable);
        if (QFileInfo(sdkGo).isExecutable()) {
            go = sdkGo;
        }
    }

    // A fixed toolchain uses the same SDK regardless of go.mod and go.work.
    const QString toolchain = env.value("GOTOOLCHAIN");
    const bool fixedToolchain = toolchain == "local" || (toolchain.startsWith("go") && !toolchain.contains('+'));
    if (fixedToolchain && !go.isEmpty()) {
        auto *manager = getEnvManager(app);
        auto *current = manager ? manager->currentEnv() : nullptr;
        if (current) {
            const auto resolved = current->goEnvMap();
            if (resolved.value("GOROOT") == goroot && resolved.value("GOTOOLCHAIN") == toolchain) {
                return {};
            }
        }
    }

    if (go.isEmpty()) {
        const auto paths = env.value("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
        if (!paths.isEmpty()) {
            go = QStandardPaths::findExecutable(goExecutable, paths);
        }
    }
    return go;
}

inline void resolveGoToolchainEnvironment(IApplication *app, QProcessEnvironment &env,
                                          const QString &workingDirectory, int timeout = 3000)
{
    const QString go = goToolchainQueryExecutable(app,env);
    if (go.isEmpty()) {
        return;
    }
    QProcessEnvironment queryEnv = env;
    // Let GOTOOLCHAIN select the actual toolchain instead of pinning go to a stale GOROOT.
    queryEnv.remove("GOROOT");
    QProcess process;
    process.setProcessEnvironment(queryEnv);
    if (!workingDirectory.isEmpty()) {
        process.setWorkingDirectory(workingDirectory);
    }
    process.start(go,QStringList() << "env" << "GOROOT");
    if (!process.waitForFinished(timeout)) {
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(100);
        }
        return;
    }
    if (process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0) {
        const QString selected = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
        if (!selected.isEmpty()) {
            env.insert("GOROOT", selected);
        }
    }
}

inline QString getDefaultGOOS()
{
    const char* goos = "";
#ifdef Q_OS_WIN
    goos = "windows";
#endif
#ifdef Q_OS_LINUX
    goos = "linux";
#endif
#ifdef Q_OS_DARWIN
    goos = "darwin";
#endif
#ifdef Q_OS_FREEBSD
    goos = "freebsd";
#endif
#ifdef Q_OS_OPENBSD
    goos = "openbsd";
#endif
	return goos;
}

inline bool hasGoEnv(const QProcessEnvironment &env)
{
    return env.contains("GOROOT") && env.contains("GOARCH");
}

inline QProcessEnvironment getSysEnvironment(LiteApi::IApplication *app)
{
    QProcessEnvironment env = getCurrentEnvironment(app);
    IEnvManager *mgr = LiteApi::getEnvManager(app);
    if (mgr) {
        LiteApi::IEnv *ce = mgr->currentEnv();
        if (ce) {
            QMapIterator<QString,QString> i(ce->goEnvMap());
            while(i.hasNext()) {
                i.next();
                // Leave Go free to derive the cache from a project's GOPATH.
                if (i.key() != "GOMODCACHE") {
                    env.insert(i.key(),i.value());
                }
            }
        }
    }

    return env;
}


inline QStringList normalizedGoPaths(const QStringList &input)
{
    QStringList paths;
    for (const QString &entry : input) {
        const QString path = entry.trimmed();
        if (!path.isEmpty()) {
            paths.append(QDir::toNativeSeparators(path));
        }
    }
    paths.removeDuplicates();
    return paths;
}

inline QMap<QString, QString> legacyGoOverrides(IApplication *app, const QProcessEnvironment &env)
{
    auto *settings = app->settings();
    struct Override {
        const char *name;
        const char *enabledKey;
        const char *valueKey;
    };
    static const Override moduleSettings[] = {
        {"GO111MODULE", "liteide/use111gomodule", "liteide/go111module"},
        {"GOPROXY", "liteide/usegoproxy", "liteide/goproxy"},
        {"GOPRIVATE", "liteide/usegoprivate", "liteide/goprivate"},
        {"GONOPROXY", "liteide/usegonoproxy", "liteide/gonoproxy"},
        {"GONOSUMDB", "liteide/usegonosumdb", "liteide/gonosumdb"},
    };
    QMap<QString, QString> overrides;
    for (const auto &item : moduleSettings) {
        if (settings->value(item.enabledKey, false).toBool()) {
            overrides.insert(item.name, settings->value(item.valueKey).toString());
        }
    }
    QStringList paths;
    if (settings->contains("liteide/gopathOverride")) {
        paths = normalizedGoPaths(settings->value("liteide/gopathOverride").toStringList());
    } else if (settings->value("liteide/uselitegopath", true).toBool()) {
        paths = normalizedGoPaths(settings->value("liteide/gopath").toStringList());
        if (!paths.isEmpty() && settings->value("liteide/usesysgopath", true).toBool()) {
            paths = normalizedGoPaths(env.value("GOPATH").split(QDir::listSeparator()) + paths);
        }
    }
    if (!paths.isEmpty()) {
        overrides.insert("GOPATH", paths.join(QDir::listSeparator()));
    }
    return overrides;
}

inline QStringList projectGopathOverride(IApplication *app, const QString &key, const QProcessEnvironment &env)
{
    auto *settings = app->settings();
    if (!settings->value(key + "#use_custom_gopath", false).toBool()) {
        return {};
    }
    if (settings->contains(key + "#gopathOverride")) {
        return normalizedGoPaths(settings->value(key + "#gopathOverride").toStringList());
    }

    QStringList paths;
    if (settings->value(key + "#inherit_sys_gopath", true).toBool()) {
        paths = env.value("GOPATH").split(QDir::listSeparator());
    }
    if (settings->value(key + "#inherit_lite_gopath", true).toBool()) {
        paths.append(settings->value("liteide/gopath").toStringList());
    }
    if (settings->value(key + "#custom_gopath", false).toBool()) {
        paths.append(settings->value(key + "#gopath").toStringList());
    }
    return normalizedGoPaths(paths);
}

inline QProcessEnvironment getGoEnvironment(IApplication *app, const QString &projectKey = {})
{
    QProcessEnvironment env = getSysEnvironment(app);
    const auto separator = QDir::listSeparator();
    const QString goos = env.value("GOOS", getDefaultGOOS());
    if (!env.contains("GOEXE")) {
        env.insert("GOEXE", goos == "windows" ? QStringLiteral(".exe") : QString());
    }

    QStringList paths;
    if (!projectKey.isEmpty()) {
        paths = projectGopathOverride(app, projectKey, env);
    }
    if (!app->settings()->contains(ENVIRONMENT_VARIABLES)) {
        const auto overrides = legacyGoOverrides(app, env);
        for (auto it = overrides.cbegin(); it != overrides.cend(); ++it) {
            env.insert(it.key(), it.value());
        }
    }
    if (!paths.isEmpty()) {
        env.insert("GOPATH", paths.join(separator));
    } else {
        paths = normalizedGoPaths(env.value("GOPATH").split(separator));
    }

    const QString goroot = env.value("GOROOT");
    if (!goroot.isEmpty()) {
        paths.prepend(goroot);
    }
    QStringList executablePaths = env.value("PATH").split(separator, Qt::SkipEmptyParts);
    const QString gobin = env.value("GOBIN");
    if (!gobin.isEmpty()) {
        executablePaths.append(gobin);
    }
    const QString goarch = env.value("GOARCH");
    for (const QString &path : paths) {
        const QDir dir(path);
        executablePaths.append(dir.filePath("bin"));
        executablePaths.append(dir.filePath("bin/" + goos + '_' + goarch));
    }
    executablePaths.removeDuplicates();
    env.insert("PATH", executablePaths.join(separator));
    return env;
}

inline QStringList getGOPATH(LiteApi::IApplication *app, bool includeGoroot)
{
    QProcessEnvironment env = getGoEnvironment(app);
#ifdef Q_OS_WIN
    QString sep = ";";
#else
    QString sep = ":";
#endif
    QStringList pathList;
    QString goroot = QDir::toNativeSeparators(env.value("GOROOT"));
    if (includeGoroot) {
        pathList.append(goroot);
    }
    foreach (QString path, env.value("GOPATH").split(sep,qtSkipEmptyParts)) {
        pathList.append(QDir::toNativeSeparators(path));
    }
    if (!includeGoroot) {
        pathList.removeAll(goroot);
    }
    pathList.removeDuplicates();
    return pathList;
}

inline QString getGOROOT(LiteApi::IApplication *app)
{
    QProcessEnvironment env = getGoEnvironment(app);
    resolveGoToolchainEnvironment(app,env,QString());
    return env.value("GOROOT");
}

inline QString lookupSrcRoot(const QString &buildFilePath)
{
    int index = buildFilePath.indexOf("/src/");
    if (index < 0) {
        return QString();
    }
    return buildFilePath.left(index+4);
}

inline QString lookupParentHasCustom(LiteApi::IApplication *app, const QString &buildFilePath, const QString &srcRoot, QString *pCustomParent = 0)
{
    QFileInfo info(buildFilePath);
    QString parent = info.path();

    if (parent == srcRoot || info.dir().isRoot()) {
        return QString();
    }
    QString customKey = "litebuild-custom/"+parent;
    bool use_custom_gopath = app->settings()->value(customKey+"#use_custom_gopath",false).toBool();
    if (use_custom_gopath) {
        if (pCustomParent) {
            *pCustomParent = parent;
        }
        return customKey;
    }
    return lookupParentHasCustom(app,parent,srcRoot,pCustomParent);
}

inline QProcessEnvironment getProjectGoEnvironment(LiteApi::IApplication *app, const QString &buildFilePath, QString *pCustomBuildPath = 0)
{
    if (buildFilePath.isEmpty()) {
        return getGoEnvironment(app);
    }
    QString customKey = "litebuild-custom/"+buildFilePath;
    QString customBuildPath = buildFilePath;
    bool use_custom_gopath = app->settings()->value(customKey+"#use_custom_gopath",false).toBool();
    if (!use_custom_gopath) {
        QString srcRoot = lookupSrcRoot(buildFilePath);
        if (!srcRoot.isEmpty()) {
            customKey = lookupParentHasCustom(app,buildFilePath,srcRoot, &customBuildPath);
            if (!customKey.isEmpty()) {
                use_custom_gopath = true;
            }
        }
    }
    if (use_custom_gopath && pCustomBuildPath) {
        *pCustomBuildPath = customBuildPath;
    }
    return getGoEnvironment(app, use_custom_gopath ? customKey : QString());
}

inline QProcessEnvironment getCustomGoEnvironment(LiteApi::IApplication *app, const QString &buildFilePath, QString *pCustomBuildPath = 0)
{
    QProcessEnvironment env = getProjectGoEnvironment(app,buildFilePath,pCustomBuildPath);
    resolveGoToolchainEnvironment(app,env,buildFilePath);
    return env;
}

inline QProcessEnvironment getCustomGoEnvironment(LiteApi::IApplication *app, LiteApi::IEditor *editor)
{
    QString buildFilePath;
    if (editor) {
        QString filePath = editor->filePath();
        if (!filePath.isEmpty()) {
            buildFilePath = QFileInfo(filePath).path();
        }
    }
    return getCustomGoEnvironment(app,buildFilePath);
}

} //namespace LiteApi


#endif //LITEENVAPI_H
