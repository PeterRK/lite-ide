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
// Module: golangedit.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef GOLANGEDIT_H
#define GOLANGEDIT_H

#include <liteapi/liteapi.h>
#include <liteeditorapi/liteeditorapi.h>
#include <liteenvapi/liteenvapi.h>
#include "processex/processex.h"
#include "golangfilesearch.h"
class GoAddTagsDialog;
class GoRemoveTagsDialog;

class GolangEdit : public QObject
{
    Q_OBJECT
public:
    explicit GolangEdit(LiteApi::IApplication *app, QObject *parent = 0);
    QTextCursor textCursorForPos(const QPoint &globalPos);
public slots:
    void currentEnvChanged(LiteApi::IEnv*);
    void applyOption(const QString &option);
    void editorCreated(LiteApi::IEditor*);
    void currentEditorChanged(LiteApi::IEditor*);
    void updateLink(const QTextCursor &cursor, const QPoint &pos, bool nav);
    void aboutToShowContextMenu();
    void editorViewGodoc();
    void editorFindInfo();
    void editorJumpToDecl();
    void editorFindUsages();
    void editorFindUsagesGlobal();
    void editorFindUsagesSkipGoroot();
    void editorFindUsagesSkipTests();
    void editorRenameSymbol();
    void editorRenameSymbolGlobal();
    void editorRenameSymbolSkipGoroot();
    void editorComment();
    void findDefStarted();
    void findDefFinish(int code,QProcess::ExitStatus status);
    void findInfoStarted();
    void findInfoFinish(int, QProcess::ExitStatus);
    void findInfoGopherOutput(const QByteArray &data,bool bError);
    void findLinkStarted();
    void findLinkFinish(int, QProcess::ExitStatus);
    void searchTextChanged(const QString &word);
    void goAddTags();
    void goRemoveTags();
    void execGoModifyTags(const QString &args);
    QString getGoModifyTagsInfo() const;
    int byteOffsetToColumn(const QString &fileName, int line, int col);
private:
    void updateUsageActions();
    bool m_hasLegacyUsages = false;

protected:
    LiteApi::IApplication *m_liteApp;
    LiteApi::IEnvManager  *m_envManager;
    LiteApi::ILiteEditor  *m_editor;
    QPlainTextEdit        *m_plainTextEdit;
    bool m_enableMouseUnderInfo;
    bool m_enableMouseNavigation;
    bool m_gorootSourceReadOnly;
    bool m_useGocodeInfo;
    bool m_useGoModule;
    QTextCursor m_linkCursor;
    LiteApi::Link m_lastLink;
    QAction *m_findInfoAct;
    QAction *m_jumpDeclAct;
    QAction *m_jumpDeclToolBarAct;
    QAction *m_findUseAct;
    QAction *m_findAllUseWithGorootAct;
    QAction *m_findAllUseSkipGorootAct;
	QAction *m_findAllUseSkipTestsAct;
    QAction *m_renameSymbolAct;
    QAction *m_renameAllSymbolWithGorootAct;
    QAction *m_renameAllSymbolSkipGorootAct;
    QAction *m_viewGodocAct;
    QAction *m_goAddTagsAct;
    QAction *m_goRemoveTagAct;
    Process  *m_findDefProcess;
    Process  *m_findInfoProcess;
    Process  *m_findLinkProcess;
    //GopherLib m_findInfoGopher;
    QByteArray  m_findDefData;
    QByteArray  m_srcData;
    QTextCursor m_lastCursor;
    QTextCursor m_findLastCursor;
    QByteArray  m_findInfoData;
    GolangFileSearch *m_fileSearch;
    GoAddTagsDialog  *m_addTagsDlg;
    GoRemoveTagsDialog *m_removeTagsDlg;
};

#endif // GOLANGEDIT_H
