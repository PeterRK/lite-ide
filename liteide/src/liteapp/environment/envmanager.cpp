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
// Module: envmanager.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "envmanager.h"
#include "environmentsettings.h"
#include "liteenvoptionfactory.h"
#include "fileutil/fileutil.h"
#include "processex/processex.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSignalBlocker>

namespace {

const QStringList &goEnvironmentKeys()
{
    static const QStringList keys{
        "GOROOT", "GOPATH", "GOEXE", "GOOS", "GOARCH", "GOBIN", "GOVERSION",
        "GOTOOLCHAIN", "GOMODCACHE"
    };
    return keys;
}

void applyEnvironment(QProcessEnvironment &env, const QList<EnvironmentSettings::Variable> &definitions)
{
#ifdef Q_OS_WIN
    static const QRegularExpression variable(QStringLiteral(R"(%(\w+)%|\$\((\w+)\))"));
#else
    static const QRegularExpression variable(QStringLiteral(R"(\$(\w+)|\$\((\w+)\))"));
#endif
    for (const auto &definition : definitions) {
        if (!definition.expand) {
            env.insert(definition.name, definition.value);
            continue;
        }
        QString value = definition.value;
        QList<QRegularExpressionMatch> matches;
        auto it = variable.globalMatch(value);
        while (it.hasNext()) {
            matches.append(it.next());
        }
        for (auto match = matches.crbegin(); match != matches.crend(); ++match) {
            const QString key = match->captured(match->capturedStart(1) >= 0 ? 1 : 2);
            if (env.contains(key)) {
                value.replace(match->capturedStart(), match->capturedLength(), env.value(key));
            }
        }
        env.insert(definition.name, value);
    }
}

void applyTerminalDefaults(QProcessEnvironment &env)
{
    QString terminal;
    QString terminalArgs;
    QString execOptions;
#if defined(Q_OS_WIN)
    terminal = env.value(QStringLiteral("ComSpec"), QStringLiteral("cmd.exe"));
    execOptions = QStringLiteral("/C");
#elif defined(Q_OS_MACOS)
    terminal = QStringLiteral("/usr/bin/open");
    terminalArgs = execOptions = QStringLiteral("-a Terminal");
#else
    struct Terminal { const char *name; const char *execOption; };
    static constexpr Terminal candidates[] = {
#ifdef Q_OS_LINUX
        {"x-terminal-emulator", "-e"}, {"gnome-terminal", "--"}, {"konsole", "-e"},
        {"xfce4-terminal", "-x"},
#endif
        {"xterm", "-e"}
    };
    terminal = candidates[0].name;
    execOptions = candidates[0].execOption;
    for (const auto &candidate : candidates) {
        if (!FileUtil::lookPath(candidate.name, env, false).isEmpty()) {
            terminal = candidate.name;
            execOptions = candidate.execOption;
            break;
        }
    }
#endif
    if (!terminal.isEmpty()) {
        const auto setDefault = [&](const QString &key, const QString &value) {
            if (!env.contains(key)) {
                env.insert(key, value);
            }
        };
        setDefault(QStringLiteral("LITEIDE_TERM"), terminal);
        setDefault(QStringLiteral("LITEIDE_TERMARGS"), terminalArgs);
        setDefault(QStringLiteral("LITEIDE_EXEC"), terminal);
        setDefault(QStringLiteral("LITEIDE_EXECOPT"), execOptions);
    }
}

QStringList goBinDirectories(const QProcessEnvironment &env)
{
#ifdef Q_OS_WIN
    QStringList dirs;
    for (const auto *key : {"ProgramW6432", "ProgramFiles"}) {
        const QString root = env.value(QLatin1String(key));
        if (!root.isEmpty()) {
            dirs.append(QDir(root).filePath(QStringLiteral("Go/bin")));
        }
    }
    return dirs;
#else
    Q_UNUSED(env);
#ifdef Q_OS_MACOS
#ifdef Q_PROCESSOR_ARM
    return {"/opt/homebrew/bin", "/usr/local/bin", "/usr/local/go/bin"};
#else
    return {"/usr/local/bin", "/usr/local/go/bin", "/opt/homebrew/bin"};
#endif
#else
    return {"/usr/local/go/bin", "/usr/local/bin", "/usr/bin"};
#endif
#endif
}

} // namespace

Env::Env(LiteApi::IApplication *app, QObject *parent)
    : LiteApi::IEnv(parent), m_app(app), m_query(new Process(this))
{
    updateEnvironment();
    connect(m_query, &QProcess::finished, this, &Env::finished);
    connect(m_query, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            emit goenvError(m_query->errorString());
        }
    });
}

QProcessEnvironment &Env::environment()
{
    return m_env;
}

QMap<QString, QString> Env::goEnvMap() const
{
    QMap<QString, QString> values;
    for (const auto &key : goEnvironmentKeys()) {
        const auto value = m_goEnv.constFind(key);
        if (value != m_goEnv.cend()) {
            values.insert(key, value.value());
        }
    }
    return values;
}

QProcessEnvironment Env::settingsEnvironment() const
{
    QProcessEnvironment env = m_env;
    for (auto it = m_goEnv.cbegin(); it != m_goEnv.cend(); ++it) {
        env.insert(it.key(), it.value());
    }
    return env;
}

void Env::updateEnvironment()
{
    m_env = QProcessEnvironment::systemEnvironment();
    applyTerminalDefaults(m_env);
    m_env.insert(QStringLiteral("LITEIDE_ROOT_PATH"), m_app->rootPath());
    m_env.insert(QStringLiteral("LITEIDE_APP_PATH"), m_app->applicationPath());
    m_env.insert(QStringLiteral("LITEIDE_TOOL_PATH"), m_app->toolPath());
    m_env.insert(QStringLiteral("LITEIDE_RES_PATH"), m_app->resourcePath());
    m_env.insert(QStringLiteral("LITEIDE_PLUGIN_PATH"), m_app->pluginPath());
    applyEnvironment(m_env, EnvironmentSettings::definitions(m_app));

    const QString goroot = m_env.value(QStringLiteral("GOROOT"));
    if (!goroot.isEmpty()) {
        const QString bin = QDir::toNativeSeparators(QDir(goroot).filePath(QStringLiteral("bin")));
        if (!FileUtil::lookPathInDir(QStringLiteral("go"), bin).isEmpty()) {
            auto paths = m_env.value(QStringLiteral("PATH")).split(QDir::listSeparator(), Qt::SkipEmptyParts);
            paths.removeAll(bin);
            paths.prepend(bin);
            m_env.insert(QStringLiteral("PATH"), paths.join(QDir::listSeparator()));
        }
    }
    if (FileUtil::lookPath(QStringLiteral("go"), m_env, false).isEmpty()) {
        for (const auto &dir : goBinDirectories(m_env)) {
            if (!FileUtil::lookPathInDir(QStringLiteral("go"), dir).isEmpty()) {
                auto paths = m_env.value(QStringLiteral("PATH")).split(QDir::listSeparator(), Qt::SkipEmptyParts);
                paths.append(QDir::toNativeSeparators(dir));
                m_env.insert(QStringLiteral("PATH"), paths.join(QDir::listSeparator()));
                break;
            }
        }
    }
}

void Env::reload()
{
    {
        const QSignalBlocker blocker(m_query);
        m_query->stopAndWait(100, 200);
    }
    updateEnvironment();
    m_goEnv.clear();

    const QString go = FileUtil::lookPath(QStringLiteral("go"), m_env, false);
    if (go.isEmpty()) {
        emit goenvError(QStringLiteral("Could not find go in the configured environment."));
        return;
    }
    m_query->setProcessEnvironment(m_env);
    QStringList arguments{"env", "-json"};
    arguments += goEnvironmentKeys();
    // These values are shown in Settings. Go should continue deriving them for each subprocess.
    arguments += {"GOPROXY", "GOPRIVATE", "GONOPROXY", "GOSUMDB", "GONOSUMDB", "CGO_ENABLED"};
    m_query->start(go, arguments);
}

void Env::finished(int code, QProcess::ExitStatus status)
{
    if (code != 0 || status != QProcess::NormalExit) {
        emit goenvError(QString::fromUtf8(m_query->readAllStandardError()).trimmed());
        return;
    }
    const QJsonDocument document = QJsonDocument::fromJson(m_query->readAllStandardOutput());
    if (!document.isObject()) {
        emit goenvError(QStringLiteral("Could not read the output of go env -json."));
        return;
    }
    const auto values = document.object();
    for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
        m_goEnv.insert(it.key(), it.value().toString());
    }
    emit goenvChanged();
}

EnvManager::EnvManager(QObject *parent)
    : LiteApi::IEnvManager(parent), m_env(nullptr)
{
}

bool EnvManager::initWithApp(LiteApi::IApplication *app)
{
    if (!LiteApi::IEnvManager::initWithApp(app)) {
        return false;
    }
    m_env = new Env(app, this);
    app->extension()->addObject("LiteApi.IEnvManager", this);
    connect(app, &LiteApi::IApplication::loaded, this, &EnvManager::reloadCurrentEnv);
    app->optionManager()->addFactory(new LiteEnvOptionFactory(app, this));
    connect(m_env, &LiteApi::IEnv::goenvChanged, this, &EnvManager::notifyChanged);
    connect(m_env, &LiteApi::IEnv::goenvError, this, [this](const QString &message) {
        m_liteApp->appendLog(QStringLiteral("Go environment"), message, true);
        notifyChanged();
    });
    return true;
}

LiteApi::IEnv *EnvManager::currentEnv() const
{
    return m_env;
}

QProcessEnvironment EnvManager::currentEnvironment() const
{
    return m_env->environment();
}

void EnvManager::reloadCurrentEnv()
{
    m_env->reload();
}

void EnvManager::notifyChanged()
{
    emit currentEnvChanged(m_env);
}
