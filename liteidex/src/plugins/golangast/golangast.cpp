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
// Module: golangast.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "golangast.h"
#include "golangastitem.h"
#include "golangasticon.h"
#include "astwidget.h"
#include "liteenvapi/liteenvapi.h"
#include "golangast_global.h"
#include "fileutil/fileutil.h"

#include <QStackedWidget>
#include <QDockWidget>
#include <QVBoxLayout>
#include <QFileInfo>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QSortFilterProxyModel>
#include <QTimer>
#include <QDir>
#include <QAction>
#include <QLabel>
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

GolangAst::GolangAst(LiteApi::IApplication *app, QObject *parent) :
    LiteApi::IGolangAst(parent),
    m_liteApp(app)
{
    m_astviewSep = ",,,";
    m_currentEditor = 0;
    m_currentPlainTextEditor = 0;
    m_blankWidget = new QLabel(tr("No outline available"));
    m_blankWidget->setAlignment(Qt::AlignCenter);

    m_stackedWidget = new QStackedWidget;
    m_stackedWidget->addWidget(m_blankWidget);

    m_processFile = new QProcess(this);
    m_timerFile = new QTimer(this);
    m_timerFile->setSingleShot(true);

    m_syncOutlineAct = new QAction(QIcon("icon:images/sync.png"),tr("Synchronize with editor"),this);
    m_syncOutlineAct->setCheckable(true);

    m_outlineToolAct = m_liteApp->toolWindowManager()->addToolWindow(Qt::LeftDockWidgetArea,m_stackedWidget,"GoOutline",tr("Go Outline"),false, QList<QAction*>() << m_syncOutlineAct);

    connect(m_outlineToolAct,SIGNAL(toggled(bool)),this,SLOT(astFileEnable(bool)));

    connect(m_liteApp->editorManager(),SIGNAL(editorAboutToClose(LiteApi::IEditor*)),this,SLOT(editorAboutToClose(LiteApi::IEditor*)));
    connect(m_liteApp->editorManager(),SIGNAL(currentEditorChanged(LiteApi::IEditor*)),this,SLOT(editorChanged(LiteApi::IEditor*)));
    connect(m_liteApp->editorManager(),SIGNAL(editorSaved(LiteApi::IEditor*)),this,SLOT(editorSaved(LiteApi::IEditor*)));
    connect(m_processFile,SIGNAL(finished(int,QProcess::ExitStatus)),this,SLOT(finishedProcessFile(int,QProcess::ExitStatus)));
    connect(m_processFile, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && m_currentEditor &&
            m_requestedFile == m_currentEditor->filePath()) {
            m_stackedWidget->setCurrentWidget(m_blankWidget);
        }
    });
    connect(m_timerFile,SIGNAL(timeout()),this,SLOT(updateAstNowFile()));
    connect(m_syncOutlineAct,SIGNAL(triggered(bool)),this,SLOT(syncOutline(bool)));

    m_liteApp->extension()->addObject("LiteApi.IGolangAst",this);
    connect(app, &LiteApi::IApplication::loaded, this, [this] {
        m_documentSymbols = LiteApi::findExtensionObject<LiteApi::IGoDocumentSymbols*>(
            m_liteApp, "LiteApi.IGoDocumentSymbols");
        if (!m_documentSymbols) {
            return;
        }
        connect(m_documentSymbols, &LiteApi::IGoDocumentSymbols::documentSymbolsReady,
                this, &GolangAst::documentSymbolsReady);
        connect(m_documentSymbols, &LiteApi::IGoDocumentSymbols::documentSymbolsAvailabilityChanged,
                this, [this] {
            m_documentSymbolsRequest = 0;
            m_requestedFile.clear();
            if (m_currentEditor) {
                m_timerFile->start(0);
            }
        });
        connect(m_documentSymbols, &QObject::destroyed, this, [this] {
            m_documentSymbols = nullptr;
            m_documentSymbolsRequest = 0;
        });
    });

    m_isSyncOutline = m_liteApp->settings()->value(GOLANGAST_OUTLINE_SYNCEDITOR,false).toBool();
    m_syncOutlineAct->setChecked(m_isSyncOutline);
}

GolangAst::~GolangAst()
{
    if (m_timerFile->isActive()) {
        m_timerFile->stop();
    }
    delete m_processFile;
    m_liteApp->toolWindowManager()->removeToolWindow(m_stackedWidget);
    delete m_stackedWidget;
}

QIcon GolangAst::iconFromTag(const QString &tag, bool pub) const
{
    return GolangAstIcon::instance()->iconFromTag(tag,pub);
}

QIcon GolangAst::iconFromTagEnum(LiteApi::ASTTAG_ENUM tag, bool pub) const
{
    return GolangAstIcon::instance()->iconFromTagEnum(tag,pub);
}

void GolangAst::astFileEnable(bool b)
{
    editorChanged(b ? m_liteApp->editorManager()->currentEditor() : nullptr);
}

void GolangAst::editorAboutToClose(LiteApi::IEditor *editor)
{
    if (editor == m_currentEditor) {
        editorChanged(nullptr);
    }
    AstWidget *w = m_editorAstWidgetMap.value(editor);
    if (w == 0) {
        return;
    }
    m_stackedWidget->removeWidget(w);
    m_editorAstWidgetMap.remove(editor);
    w->deleteLater();
}

void GolangAst::editorChanged(LiteApi::IEditor *editor)
{
    m_timerFile->stop();
    m_documentSymbolsRequest = 0;
    m_requestedFile.clear();
    if (m_currentPlainTextEditor) {
        disconnect(m_currentPlainTextEditor, nullptr, this, nullptr);
    }
    m_currentPlainTextEditor = nullptr;
    m_currentEditor = nullptr;
    if (!m_outlineToolAct->isChecked() || !editor || QFileInfo(editor->filePath()).suffix() != "go") {
        m_stackedWidget->setCurrentWidget(m_blankWidget);
        return;
    }

    m_currentEditor = editor;
    m_currentPlainTextEditor = LiteApi::getPlainTextEdit(editor);
    if (m_currentPlainTextEditor) {
        connect(m_currentPlainTextEditor, &QPlainTextEdit::cursorPositionChanged, this, &GolangAst::editorPositionChanged);
        connect(m_currentPlainTextEditor, &QPlainTextEdit::textChanged, this, [this] {
            if (m_documentSymbols && m_documentSymbols->documentSymbolsAvailable()) {
                m_documentSymbolsRequest = 0;
                m_timerFile->start(1000);
            }
        });
    }
    AstWidget *outline = m_editorAstWidgetMap.value(editor);
    if (!outline) {
        outline = new AstWidget(true, m_liteApp);
        m_stackedWidget->addWidget(outline);
        m_editorAstWidgetMap.insert(editor, outline);
    }
    outline->setWorkPath(QFileInfo(editor->filePath()).absolutePath());
    m_stackedWidget->setCurrentWidget(outline);
    m_timerFile->start(1000);
}

void GolangAst::editorSaved(LiteApi::IEditor *editor)
{
    if (editor && editor == m_currentEditor) {
        editorChanged(editor);
    }
}

void GolangAst::updateAstNowFile()
{
    if (!m_currentEditor) {
        return;
    }
    if (m_documentSymbols) {
        m_documentSymbolsRequest = m_documentSymbols->requestDocumentSymbols(m_currentEditor);
        if (m_documentSymbolsRequest != 0) {
            m_requestedFile.clear();
            return;
        }
    }
    requestLegacyOutline();
}

void GolangAst::requestLegacyOutline()
{
    const QString gotools = FileUtil::findExecute(LiteApi::getGotools(m_liteApp));
    if (gotools.isEmpty()) {
        m_stackedWidget->setCurrentWidget(m_blankWidget);
        return;
    }
    if (m_processFile->state() != QProcess::NotRunning) {
        m_timerFile->start(100);
        return;
    }
    m_requestedFile = m_currentEditor->filePath();
    QFileInfo file(m_requestedFile);
    QStringList args;
    args << "astview" << "-end" << "-todo" << "-outline" << "-sep" << m_astviewSep << "-tp" << file.fileName();
    m_processFile->setWorkingDirectory(file.absolutePath());
    m_processFile->setEnvironment(LiteApi::getGoEnvironment(m_liteApp).toStringList());
    m_processFile->start(gotools, args);
}

void GolangAst::documentSymbolsReady(int id, const QJsonArray &symbols, bool success)
{
    if (id != m_documentSymbolsRequest || !m_currentEditor) {
        return;
    }
    m_documentSymbolsRequest = 0;
    if (!success) {
        requestLegacyOutline();
        return;
    }
    auto *outline = m_editorAstWidgetMap.value(m_currentEditor);
    outline->updateDocumentSymbols(symbols, QFileInfo(m_currentEditor->filePath()).fileName());
    m_stackedWidget->setCurrentWidget(outline);
    editorPositionChanged();
}

void GolangAst::syncOutline(bool b)
{
    m_isSyncOutline = b;
    m_liteApp->settings()->setValue(GOLANGAST_OUTLINE_SYNCEDITOR,m_isSyncOutline);
}

void GolangAst::editorPositionChanged()
{
    if (!m_currentEditor || !m_currentPlainTextEditor) {
        return;
    }
    QTextCursor cursor = m_currentPlainTextEditor->textCursor();
    if (m_isSyncOutline && m_outlineToolAct->isChecked()) {
        AstWidget *w = m_editorAstWidgetMap.value(m_currentEditor);
        if (w) {
            w->trySyncIndex(m_currentEditor->filePath(),cursor.blockNumber(),cursor.positionInBlock());
        }
    }
}

void GolangAst::finishedProcessFile(int code,QProcess::ExitStatus status)
{
    const QByteArray data = m_processFile->readAllStandardOutput();
    if (m_documentSymbolsRequest != 0 || !m_currentEditor || m_currentEditor->filePath() != m_requestedFile) {
        return;
    }
    auto *outline = m_editorAstWidgetMap.value(m_currentEditor);
    if (!outline || code != 0 || status != QProcess::NormalExit || data.isEmpty()) {
        m_stackedWidget->setCurrentWidget(m_blankWidget);
        return;
    }
    outline->updateModel(data, m_astviewSep);
    m_stackedWidget->setCurrentWidget(outline);
    editorPositionChanged();
}
