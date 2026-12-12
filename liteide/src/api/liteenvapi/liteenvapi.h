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

inline IEnvManager *getEnvManager(LiteApi::IApplication* app)
{
    return LiteApi::findExtensionObject<IEnvManager*>(app,"LiteApi.IEnvManager");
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
    const auto sep = QDir::listSeparator();
    QStringList pathList;
    foreach (QString path, e.value("PATH").split(sep,Qt::SkipEmptyParts)) {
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
        const QFileInfo info(sdkGo);
        if (info.isFile() && info.isExecutable()) {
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
#ifdef Q_OS_NETBSD
    goos = "netbsd";
#endif
	return goos;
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
                // Let Go derive its default cache unless GOMODCACHE is set in the environment.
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

inline QProcessEnvironment getGoEnvironment(IApplication *app)
{
    QProcessEnvironment env = getSysEnvironment(app);
    const auto separator = QDir::listSeparator();
    const QString goos = env.value("GOOS", getDefaultGOOS());
    if (!env.contains("GOEXE")) {
        env.insert("GOEXE", goos == "windows" ? QStringLiteral(".exe") : QString());
    }

    QStringList paths = normalizedGoPaths(env.value("GOPATH").split(separator));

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

inline constexpr char GoRootSourceReadOnly[] = "golangedit/gorootsourcereadonly";

inline constexpr char LastResolvedGoRoot[] = "liteide.lastResolvedGoRoot";

inline QString readOnlyGoRoot(IApplication *app)
{
    if (!app->settings()->value(GoRootSourceReadOnly, false).toBool()) return {};
    // A pending or failed go env must not unlock the SDK or supply stale paths to builds.
    const QString root = getGoEnvironment(app).value("GOROOT");
    return root.isEmpty() ? app->property(LastResolvedGoRoot).toString() : root;
}

inline QProcessEnvironment getGoEnvironmentForDirectory(IApplication *app, const QString &directory)
{
    QProcessEnvironment env = getGoEnvironment(app);
    resolveGoToolchainEnvironment(app, env, directory);
    return env;
}

} //namespace LiteApi


#endif //LITEENVAPI_H
