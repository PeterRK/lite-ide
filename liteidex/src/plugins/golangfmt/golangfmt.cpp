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
// Module: golangfmt.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "golangfmt.h"
#include "golangfmt_global.h"
#include "fileutil/fileutil.h"
#include "processex/processex.h"
#include "litebuildapi/litebuildapi.h"
#include "liteeditorapi/liteeditorapi.h"
#include "qtc_texteditor/basetextdocumentlayout.h"

#include <QDebug>
#include <QProcess>
#include <QFileInfo>
#include <QPlainTextEdit>
#include <QTextCodec>
#include <QTextCursor>
#include <QTextBlock>
#include <QScrollBar>
#include <QRegExp>
#include <utility>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

GolangFmt::GolangFmt(LiteApi::IApplication *app,QObject *parent) :
    QObject(parent),
    m_liteApp(app),
    m_fixImports(false),
    m_autofmt(true),
    m_syncfmt(false),
    m_timeout(600)
{
    m_process = new ProcessEx(this);
    connect(m_process,SIGNAL(extOutput(QByteArray,bool)),this,SLOT(fmtOutput(QByteArray,bool)));
    connect(m_process,SIGNAL(started()),this,SLOT(fmtStarted()));
    connect(m_process,SIGNAL(extFinish(bool,int,QString)),this,SLOT(fmtFinish(bool,int,QString)));
    m_toolchainQueryTimeout.setSingleShot(true);
    m_toolchainQueryTimeout.setInterval(3000);
    connect(&m_toolchainQueryTimeout, &QTimer::timeout, m_process, &QProcess::kill);

    connect(m_liteApp->editorManager(),SIGNAL(editorAboutToSave(LiteApi::IEditor*)),this,SLOT(editorAboutToSave(LiteApi::IEditor*)));
    connect(m_liteApp->optionManager(),SIGNAL(applyOption(QString)),this,SLOT(applyOption(QString)));
    applyOption("option/golangfmt");
}

void GolangFmt::applyOption(QString id)
{
    if (id != "option/golangfmt") {
        return;
    }
    m_fixImports = m_liteApp->settings()->value(GOLANGFMT_FIXIMPORTS,false).toBool();
    m_autofmt = m_liteApp->settings()->value(GOLANGFMT_AUTOFMT,true).toBool();
    m_syncfmt = m_liteApp->settings()->value(GOLANGFMT_USESYNCFMT,true).toBool();
    m_timeout = m_liteApp->settings()->value(GOLANGFMT_SYNCTIMEOUT,500).toInt();
}

QString GolangFmt::formatCommand(const QProcessEnvironment &env, const QString &fileName,
                                 bool fixImports, QStringList &args) const
{
    if (fixImports) {
        const QString goimports = FileUtil::lookupGoBin("goimports", m_liteApp, env, false);
        if (!goimports.isEmpty()) {
            if (!fileName.isEmpty()) {
                args << "-srcdir" << fileName;
            }
            return goimports;
        }
        const QString gotools = FileUtil::findExecute(LiteApi::getGotools(m_liteApp));
        if (!gotools.isEmpty()) {
            args << "gofmt" << "-fiximports" << "-d";
            return gotools;
        }
    }

    const QString gofmt = FileUtil::lookupGoSdkBin("gofmt", env);
    if (gofmt.isEmpty()) {
        m_liteApp->appendLog("gofmt", "Cannot find gofmt in the Go SDK or PATH", false);
    } else if (fixImports) {
        m_liteApp->appendLog("gofmt", "Using gofmt because goimports and gotools are unavailable", false);
    }
    return gofmt;
}

void GolangFmt::syncfmtEditor(LiteApi::IEditor *editor, int timeout, int fmtStyle)
{
    LiteApi::ITextEditor *textEditor = LiteApi::getTextEditor(editor);
    if (!textEditor) {
        return;
    }
    QString fileName = editor->filePath();
    QFileInfo info(fileName);
    if (info.suffix() != "go") {
        return;
    }

    QPlainTextEdit *ed = LiteApi::findExtensionObject<QPlainTextEdit*>(editor,"LiteApi.QPlainTextEdit");
    if (!ed) {
        return;
    }

    QString text = ed->toPlainText();
    if (text.isEmpty()) {
        return;
    }

    if (timeout < 0) {
        timeout = m_timeout;
    }

    auto env = LiteApi::getProjectGoEnvironment(m_liteApp, info.absolutePath());
    LiteApi::resolveGoToolchainEnvironment(m_liteApp, env, info.absolutePath(), qBound(1, timeout, 3000));
    QStringList args;
    const bool fixImports = fmtStyle == 2 || (fmtStyle == 0 && m_fixImports);
    const QString cmd = formatCommand(env, fileName, fixImports, args);
    if (cmd.isEmpty()) {
        return;
    }

    bool bresult = false;
    QString output, errmsg;
    QProcess process;
    process.setProcessEnvironment(env);
    process.setWorkingDirectory(info.absolutePath());
    process.start(cmd, args);

    if (!process.waitForStarted(timeout)) {
        m_liteApp->appendLog("gofmt",QString("Timed out after %1ms when starting go code format").arg(timeout),false);
        return;
    }
    process.write(text.toUtf8());
    process.closeWriteChannel();
    if (!process.waitForFinished(timeout*4)) {
        m_liteApp->appendLog("gofmt",QString("Timed out after %1ms while running go code format").arg(timeout*4),false);
        return;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        errmsg = QString::fromUtf8(process.readAllStandardError());
    } else {
        bresult = true;
        output = QString::fromUtf8(process.readAllStandardOutput());
    }

    LiteApi::ILiteEditor *liteEditor = LiteApi::getLiteEditor(editor);
    liteEditor->clearAllNavigateMark(LiteApi::EditorNavigateBad, GOLANGFMT_TAG);
    if (!bresult) {
        if (!errmsg.isEmpty()) {
            //<standard input>:23:1: expected declaration, found 'INT' 1
             foreach(QString msg,errmsg.split("\n")) {
                QRegExp re(":(\\d+):");
                if (re.indexIn(msg,16) >= 0) {
                    bool ok = false;
                    int line = re.cap(1).toInt(&ok);
                    if (ok) {
                        liteEditor->insertNavigateMark(line-1,LiteApi::EditorNavigateError,msg.mid(16), GOLANGFMT_TAG);
                    }
                }
            }
        }
        QString log = errmsg;
        errmsg.replace("<standard input>","");
        liteEditor->setNavigateHead(LiteApi::EditorNavigateError,"go code format error\n"+errmsg);
        log.replace("<standard input>",info.filePath());
        m_liteApp->appendLog("go code format error",log,fmtStyle == 0 ? false: true);
        return;
    }
    liteEditor->setNavigateHead(LiteApi::EditorNavigateNormal,"go code format success");

    if (args.contains("-d")) {
        liteEditor->loadDiff(output);
    } else {
        liteEditor->loadTextUseDiff(output);
    }
}

void GolangFmt::fmtEditor(LiteApi::IEditor *editor, bool save)
{
    if (!editor) {
        return;
    }
    if (editor->filePath().isEmpty()) {
        return;
    }
    QFileInfo info(editor->filePath());
    if (info.suffix() != "go") {
        return;
    }
    QPlainTextEdit *edit = LiteApi::getPlainTextEdit(editor);
    if (!edit) {
        return;
    }
    FormatRequest request{editor, editor->filePath(), edit->toPlainText(), {}, save, m_fixImports};
    for (auto &queued : m_formatQueue) {
        if (queued.editor == editor) {
            queued = std::move(request);
            return;
        }
    }
    const bool queueWasEmpty = m_formatQueue.isEmpty();
    m_formatQueue.append(std::move(request));
    if (queueWasEmpty) {
        // The save action still needs to write the source snapshot to disk.
        QMetaObject::invokeMethod(this, &GolangFmt::startNextFormat, Qt::QueuedConnection);
    }
}

bool GolangFmt::isCurrentFormat(const FormatRequest &request)
{
    const auto *editor = LiteApi::getPlainTextEdit(request.editor);
    return editor && !editor->document()->isModified() && request.editor->filePath() == request.filePath &&
           editor->toPlainText() == request.text;
}

void GolangFmt::startNextFormat()
{
    if (m_pendingFormat || !m_process->isStop()) {
        return;
    }
    while (!m_formatQueue.isEmpty()) {
        auto request = m_formatQueue.takeFirst();
        if (!isCurrentFormat(request)) {
            continue;
        }
        const QString directory = QFileInfo(request.filePath).absolutePath();
        request.environment = LiteApi::getProjectGoEnvironment(m_liteApp, directory);
        const QString go = LiteApi::goToolchainQueryExecutable(m_liteApp, request.environment);
        if (go.isEmpty()) {
            if (startFormatter(request)) {
                return;
            }
            continue;
        }
        auto queryEnvironment = request.environment;
        queryEnvironment.remove("GOROOT");
        m_pendingFormat = std::move(request);
        m_data.clear();
        m_errData.clear();
        m_process->setProcessEnvironment(queryEnvironment);
        m_process->setWorkingDirectory(directory);
        m_toolchainQueryTimeout.start();
        m_process->start(go, {QStringLiteral("env"), QStringLiteral("GOROOT")});
        return;
    }
}

bool GolangFmt::startFormatter(const FormatRequest &request)
{
    QStringList args;
    const QString cmd = formatCommand(request.environment, request.filePath, request.fixImports, args);
    if (cmd.isEmpty()) {
        return false;
    }

    m_data.clear();
    m_errData.clear();
    m_formatEditor = request.editor;
    m_process->setUserData(0, request.filePath);
    m_process->setUserData(1, request.text);
    m_process->setUserData(2, request.save);
    m_process->setUserData(3, args.contains("-d"));
    m_process->setProcessEnvironment(request.environment);
    m_process->setWorkingDirectory(QFileInfo(request.filePath).absolutePath());
    m_process->start(cmd, args);
    return true;
}

void GolangFmt::editorAboutToSave(LiteApi::IEditor* editor)
{
    if (!m_autofmt) {
        return;
    }
    if (m_syncfmt) {
        syncfmtEditor(editor);
    } else {
        fmtEditor(editor,true);
    }
}

void GolangFmt::gofmt()
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (!editor) {
        return;
    }
    m_liteApp->editorManager()->saveEditor(editor,false);
    syncfmtEditor(editor,30000,1);
}

void GolangFmt::goimports()
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (!editor) {
        return;
    }
    m_liteApp->editorManager()->saveEditor(editor,false);
    syncfmtEditor(editor,30000,2);
}

void GolangFmt::fmtStarted()
{
    if (!m_pendingFormat) {
        const QString text = m_process->userData(1).toString();
        m_process->write(text.toUtf8());
    }
    m_process->closeWriteChannel();
}

void GolangFmt::fmtOutput(QByteArray data,bool stdErr)
{
    if (stdErr) {
        m_errData.append(data);
        return;
    }
    m_data.append(data);
}

void GolangFmt::fmtFinish(bool error,int code,QString)
{
    if (m_pendingFormat) {
        m_toolchainQueryTimeout.stop();
        const QString goroot = QString::fromUtf8(m_data).trimmed();
        if (!error && code == 0 && !goroot.isEmpty()) {
            m_pendingFormat->environment.insert("GOROOT", goroot);
        }
        // A launch error can be reported before QProcess finishes cleaning up.
        QMetaObject::invokeMethod(this, [this] {
            auto request = std::move(*m_pendingFormat);
            m_pendingFormat.reset();
            if (!isCurrentFormat(request) || !startFormatter(request)) {
                startNextFormat();
            }
        }, Qt::QueuedConnection);
        return;
    }

    if (!m_formatQueue.isEmpty()) {
        QMetaObject::invokeMethod(this, &GolangFmt::startNextFormat, Qt::QueuedConnection);
    }
    QString fileName = m_process->userData(0).toString();
    bool save = m_process->userData(2).toBool();
    const auto editor = std::exchange(m_formatEditor, {});
    if (!editor || editor->filePath() != fileName) {
        return;
    }
    LiteApi::ILiteEditor *liteEditor = LiteApi::getLiteEditor(editor);
    if (!liteEditor) {
        return;
    }
    QPlainTextEdit *ed = LiteApi::getPlainTextEdit(editor);
    if (!ed) {
        return;
    }
    if (ed->document()->isModified() || ed->toPlainText() != m_process->userData(1).toString()) {
        return;
    }
    liteEditor->clearAllNavigateMark(LiteApi::EditorNavigateBad, GOLANGFMT_TAG);
    QTextCodec *codec = QTextCodec::codecForName("utf-8");
    if (!error && code == 0) {
        liteEditor->setNavigateHead(LiteApi::EditorNavigateNormal,"go code format success");

        const QString formatted = codec->toUnicode(m_data);
        if (m_process->userData(3).toBool()) {
            liteEditor->loadDiff(formatted);
        } else {
            liteEditor->loadTextUseDiff(formatted);
        }

        if (save) {
            m_liteApp->editorManager()->saveEditor(editor,false);
        }
    } else if (!m_errData.isEmpty()) {
        QString errmsg = codec->toUnicode(m_errData);
        if (!errmsg.isEmpty()) {
            //<standard input>:23:1: expected declaration, found 'INT' 1
            foreach(QString msg,errmsg.split("\n")) {
                QRegExp re(":(\\d+):");
                if (re.indexIn(msg,16) >= 0) {
                    bool ok = false;
                    int line = re.cap(1).toInt(&ok);
                    if (ok) {
                        liteEditor->insertNavigateMark(line-1,LiteApi::EditorNavigateError,msg.mid(16), GOLANGFMT_TAG);
                    }
                }
            }
        }
        QString log = errmsg;
        errmsg.replace("<standard input>","");
        liteEditor->setNavigateHead(LiteApi::EditorNavigateError,"go code format error\n"+errmsg);
        log.replace("<standard input>",fileName);
        m_liteApp->appendLog("go code format error",log,false);
    }
    m_data.clear();
}
