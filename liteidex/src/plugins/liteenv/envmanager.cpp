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
#include "goenvmanager.h"
#include "fileutil/fileutil.h"
#include "processex/processex.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSignalBlocker>

namespace {

QString readEnvironmentFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray contents = file.readAll();
    return contents.isEmpty() ? QStringLiteral("") : QString::fromUtf8(contents);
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

void importLegacyEnvironment(LiteApi::IApplication *app)
{
    auto *settings = app->settings();
    if (settings->contains(LiteApi::ENVIRONMENT_VARIABLES) || settings->contains(EnvironmentSettings::LEGACY_ENVIRONMENT)) {
        return;
    }
    QString id = app->globalCookie().value(QStringLiteral("--select-env")).toString();
    if (id.isEmpty()) {
        id = settings->value(QStringLiteral("liteenv/currentenvid"), QStringLiteral("system")).toString();
    }
    QString definitions;
    if (!id.isEmpty() && !id.contains(QLatin1Char('/')) && !id.contains(QLatin1Char('\\'))) {
        const QString relative = QStringLiteral("/liteenv/") + id + QStringLiteral(".env");
        definitions = readEnvironmentFile(app->storagePath() + relative);
        if (definitions.isNull() && id != QStringLiteral("system")) {
            definitions = readEnvironmentFile(app->resourcePath() + relative);
        }
    }
    if (!definitions.isNull() || id == QStringLiteral("system")) {
        settings->setValue(EnvironmentSettings::LEGACY_ENVIRONMENT, definitions);
    }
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
    return m_goEnv;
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
    m_query->start(go, {QStringLiteral("env"), QStringLiteral("-json"), QStringLiteral("GOROOT"),
                        QStringLiteral("GOPATH"), QStringLiteral("GOEXE"), QStringLiteral("GOOS"),
                        QStringLiteral("GOARCH"), QStringLiteral("GOBIN"), QStringLiteral("GOVERSION"),
                        QStringLiteral("GO111MODULE"), QStringLiteral("GOTOOLCHAIN"), QStringLiteral("GOMODCACHE")});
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
    : LiteApi::IEnvManager(parent), m_env(nullptr), m_goEnvManager(new GoEnvManager(this))
{
}

bool EnvManager::initWithApp(LiteApi::IApplication *app)
{
    if (!LiteApi::IEnvManager::initWithApp(app)) {
        return false;
    }
    importLegacyEnvironment(app);
    m_env = new Env(app, this);
    app->extension()->addObject("LiteApi.IEnvManager", this);
    connect(app, &LiteApi::IApplication::loaded, this, &EnvManager::reloadCurrentEnv);
    connect(m_env, &LiteApi::IEnv::goenvChanged, this, [this] {
        auto *settings = m_liteApp->settings();
        if (!settings->contains(LiteApi::ENVIRONMENT_VARIABLES) &&
            settings->contains(EnvironmentSettings::LEGACY_ENVIRONMENT)) {
            const auto env = LiteApi::getSysEnvironment(m_liteApp);
            const bool hasOverrides = !LiteApi::legacyGoOverrides(m_liteApp, env).isEmpty();
            EnvironmentSettings::save(m_liteApp, EnvironmentSettings::editableDefinitions(m_liteApp));
            if (hasOverrides) {
                reloadCurrentEnv();
                return;
            }
        }
        notifyChanged();
    });
    connect(m_env, &LiteApi::IEnv::goenvError, this, [this](const QString &message) {
        m_liteApp->appendLog(QStringLiteral("Go environment"), message, true);
        notifyChanged();
    });
    return m_goEnvManager->initWithApp(app);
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
    m_goEnvManager->updateGoEnv();
    emit currentEnvChanged(m_env);
}
