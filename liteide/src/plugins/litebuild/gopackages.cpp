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
#include "gopackages.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <utility>

namespace GoPackages {

struct GoBuildArguments
{
    QStringList packageFlags;
    bool hasOperands = false;
};

static bool containsTestFile(const QJsonObject &package, const QString &filePath)
{
    const QDir directory(package.value("Dir").toString());
    const QFileInfo selected(filePath);
    for (const auto *key : {"TestGoFiles", "XTestGoFiles"}) {
        const QJsonArray files = package.value(key).toArray();
        for (const auto &file : files) {
            if (QFileInfo(directory, file.toString()) == selected) {
                return true;
            }
        }
    }
    return false;
}

static QString goModuleDirectory(const QString &path)
{
    QDir directory(path);
    do {
        if (QFileInfo(directory, "go.mod").isFile()) {
            return directory.absolutePath();
        }
    } while (directory.cdUp());
    return {};
}

static const QStringList goPackageValueFlags = {"-buildmode", "-compiler", "-installsuffix", "-mod",
                                               "-modfile", "-overlay", "-pkgdir", "-tags"};
static const QStringList goPackageSwitchFlags = {"-buildvcs", "-race", "-msan", "-asan", "-cover"};

static std::optional<GoBuildArguments> parseGoBuildArguments(const QStringList &arguments)
{
    static const QStringList buildValueFlags = {"-asmflags", "-covermode", "-coverpkg", "-gccgoflags",
                                                "-gcflags", "-ldflags", "-p", "-pgo", "-toolexec"};
    static const QStringList buildSwitchFlags = {"-a", "-json", "-trimpath", "-v", "-work", "-x"};
    GoBuildArguments parsed;
    for (int i = 0; i < arguments.size(); ++i) {
        const QString &argument = arguments.at(i);
        if (!argument.startsWith('-') || argument == "-" || argument == "--") {
            parsed.hasOperands = true;
            return parsed;
        }
        const int equals = argument.indexOf('=');
        QString name = argument.left(equals);
        if (name.startsWith("--")) {
            name.remove(0, 1);
        }
        const bool packageFlag = goPackageValueFlags.contains(name) || goPackageSwitchFlags.contains(name)
                                 || name == "-linkshared" || name == "-modcacherw";
        const bool takesValue = goPackageValueFlags.contains(name) || buildValueFlags.contains(name);
        if (!packageFlag && !takesValue && !buildSwitchFlags.contains(name)) {
            // Leave unsupported flags to the original build command.
            return std::nullopt;
        }
        if (packageFlag) {
            parsed.packageFlags.append(argument);
        }
        if (takesValue && equals < 0) {
            if (++i == arguments.size()) {
                return std::nullopt;
            }
            if (packageFlag) {
                parsed.packageFlags.append(arguments.at(i));
            }
        }
    }
    return parsed;
}

static QStringList goRunPackageListArguments(const QStringList &patterns, const QStringList &flags)
{
    return QStringList{"list", "-e", "-find", "-f",
                       "{{if eq .Name \"main\"}}{{.ImportPath}}{{end}}"} + flags + patterns;
}

static QStringList goFileTestListArguments(const QStringList &testArguments)
{
    // go list shares the build context with go test, but does not accept test binary flags.
    QStringList listArguments = {"list", "-find", "-json=Dir,TestGoFiles,XTestGoFiles"};
    for (int i = 0; i < testArguments.size(); ++i) {
        const QString &argument = testArguments.at(i);
        if (argument == "-args" || argument == "--args" || argument == "--") {
            break;
        }
        const int equals = argument.indexOf('=');
        QString name = equals < 0 ? argument : argument.left(equals);
        if (name.startsWith("--")) {
            name.remove(0, 1);
        }
        if (name == "-C" || goPackageValueFlags.contains(name)) {
            QStringList flag{argument};
            if (equals < 0 && i + 1 < testArguments.size()) {
                flag.append(testArguments.at(++i));
            }
            if (name == "-C") {
                listArguments = QStringList{"list"} + flag + listArguments.mid(1);
            } else {
                listArguments.append(flag);
            }
        } else if (goPackageSwitchFlags.contains(name)) {
            listArguments.append(argument);
        }
    }
    listArguments.append(".");
    return listArguments;
}

QString testPattern(const QString &helper, const QString &filePath, QString &error)
{
    QProcess parser;
    parser.start(helper, {QStringLiteral("test-pattern"), filePath});
    // The helper only parses the local file and never invokes the Go toolchain.
    if (!parser.waitForFinished(1000) || parser.exitStatus() != QProcess::NormalExit) {
        error = parser.errorString();
        return {};
    }
    if (parser.exitCode() != 0) {
        error = QString::fromUtf8(parser.readAllStandardError()).trimmed();
        return {};
    }
    return QString::fromUtf8(parser.readAllStandardOutput()).trimmed();
}

bool hasBuildOperands(const QStringList &arguments)
{
    const auto parsed = parseGoBuildArguments(arguments);
    return parsed && parsed->hasOperands;
}

std::optional<Query> Query::forRun(const QString &directory, const QStringList &flags,
                                   const QStringList &command)
{
    const auto parsed = parseGoBuildArguments(flags);
    if (!parsed || parsed->hasOperands) return std::nullopt;
    const QString module = goModuleDirectory(directory);
    if (module.isEmpty()) return std::nullopt;

    // Use relative patterns so Go resolves symlinked workspaces consistently.
    const auto root = QDir::cleanPath(QDir(directory).relativeFilePath(module));
    QStringList patterns{"."};
    if (root != ".") patterns.append(root);
    Query query;
    query.m_command = command;
    query.m_arguments = goRunPackageListArguments(patterns, parsed->packageFlags);
    query.m_fallback = goRunPackageListArguments({root + "/..."}, parsed->packageFlags);
    return query;
}

Query Query::forTest(const QString &path, const QStringList &flags, const QString &pattern)
{
    Query query;
    query.m_testFile = path;
    query.m_arguments = goFileTestListArguments(flags);
    query.m_command = flags;
    int pos = 0;
    while (pos < flags.size() && flags[pos] != "-args" && flags[pos] != "--args" && flags[pos] != "--")
        ++pos;
    query.m_command.insert(pos, "-run=" + pattern);
    query.m_command.prepend("test");
    return query;
}

Query::Result Query::resolve(const QByteArray &output)
{
    if (!m_testFile.isEmpty()) {
        const auto package = QJsonDocument::fromJson(output);
        if (!package.isObject()) return Result::Invalid;
        if (!containsTestFile(package.object(), m_testFile)) return Result::Excluded;
    } else {
        const auto packages = QString::fromUtf8(output).trimmed().split('\n', Qt::SkipEmptyParts);
        if (packages.isEmpty()) {
            if (m_fallback.isEmpty()) return Result::Missing;
            m_arguments = std::exchange(m_fallback, {});
            return Result::ListAgain;
        }
        if (m_fallback.isEmpty() && packages.size() > 1) return Result::Ambiguous;
        m_command.append(packages.first().trimmed());
    }
    m_arguments = std::move(m_command);
    return Result::Ready;
}

} // namespace GoPackages
