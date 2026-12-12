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

std::optional<BuildArguments> BuildArguments::parse(const QStringList &arguments)
{
    static const QStringList buildValueFlags = {"-asmflags", "-covermode", "-coverpkg", "-gccgoflags",
                                                "-gcflags", "-ldflags", "-o", "-p", "-pgo", "-toolexec"};
    static const QStringList buildSwitchFlags = {"-a", "-json", "-trimpath", "-v", "-work", "-x"};
    BuildArguments parsed;
    parsed.arguments = arguments;
    for (int i = 0; i < arguments.size(); ++i) {
        const QString &argument = arguments.at(i);
        if (!argument.startsWith('-') || argument == "-" || argument == "--") {
            parsed.operands = arguments.mid(i);
            return parsed;
        }
        const int equals = argument.indexOf('=');
        QString name = argument.left(equals);
        if (name.startsWith("--")) {
            name.remove(0, 1);
        }
        if (name == "-C") {
            if (!parsed.directory.isEmpty() || (equals < 0 && i + 1 == arguments.size())) return std::nullopt;
            parsed.arguments.remove(i, equals < 0 ? 2 : 1);
            parsed.directory = equals < 0 ? arguments.at(++i) : argument.mid(equals + 1);
            if (parsed.directory.isEmpty()) return std::nullopt;
            continue;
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
        if (!takesValue) continue;
        QString value;
        if (equals < 0) {
            if (++i == arguments.size()) return std::nullopt;
            value = arguments.at(i);
            if (packageFlag) parsed.packageFlags.append(value);
        } else {
            value = argument.mid(equals + 1);
        }
        if (name == "-o") parsed.output = value;
        if (name == "-buildmode") {
            parsed.executableMode = value == "default" || value == "exe" || value == "pie";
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
        if (error.isEmpty()) error = parser.errorString();
        return {};
    }
    return QString::fromUtf8(parser.readAllStandardOutput()).trimmed();
}

bool BuildArguments::singlePackage() const
{
    if (operands.isEmpty()) return true;
    const auto &name = operands.first();
    if (name == "--" || name == "all" || name == "std" || name == "cmd" || name.contains("..."))
        return false;
    // Go treats a list of .go files as a single package.
    return operands.size() == 1 || name.endsWith(".go");
}

Query Query::forBuild(const BuildArguments &flags, const QStringList &command, const QString &target)
{
    // Plain Build must never search the rest of the module for a main package.
    Query query;
    query.m_buildTarget = target;
    query.m_command = command;
    query.m_arguments = QStringList{"list", "-e", "-find", "-f", "{{.Name}}"}
                        + flags.packageFlags + flags.operands;
    return query;
}

std::optional<Query> Query::forRun(const QString &directory, const BuildArguments &flags,
                                   const QStringList &command)
{
    if (!flags.operands.isEmpty()) return std::nullopt;
    const QString module = goModuleDirectory(directory);
    if (module.isEmpty()) return std::nullopt;

    // Use relative patterns so Go resolves symlinked workspaces consistently.
    const auto root = QDir::cleanPath(QDir(directory).relativeFilePath(module));
    // An explicit -C subdirectory must not silently run the parent module's main.
    if (root != "." && !flags.directory.isEmpty()) return std::nullopt;
    QStringList patterns{"."};
    if (root != ".") patterns.append(root);
    Query query;
    query.m_command = command;
    query.m_arguments = goRunPackageListArguments(patterns, flags.packageFlags);
    query.m_fallback = goRunPackageListArguments({root + "/..."}, flags.packageFlags);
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
    if (!m_buildTarget.isEmpty()) {
        // With -o, Go would write an archive even for a library.
        if (output.trimmed() == "main") {
            m_command.insert(1, "-o");
            m_command.insert(2, m_buildTarget);
        } else {
            m_buildTarget.clear();
        }
    } else if (!m_testFile.isEmpty()) {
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
