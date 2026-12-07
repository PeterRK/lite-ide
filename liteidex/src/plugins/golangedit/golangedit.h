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
class GoAddTagsDialog;
class GoRemoveTagsDialog;

class GolangEdit : public QObject
{
    Q_OBJECT
public:
    explicit GolangEdit(LiteApi::IApplication *app, QObject *parent = 0);
public slots:
    void currentEnvChanged(LiteApi::IEnv*);
    void applyOption(const QString &option);
    void editorCreated(LiteApi::IEditor*);
    void currentEditorChanged(LiteApi::IEditor*);
    void aboutToShowContextMenu();
    void editorViewGodoc();
    void goAddTags();
    void goRemoveTags();
    void execGoModifyTags(const QString &args);
    QString getGoModifyTagsInfo() const;
protected:
    LiteApi::IApplication *m_liteApp;
    LiteApi::IEnvManager  *m_envManager;
    LiteApi::ILiteEditor  *m_editor = nullptr;
    QPlainTextEdit        *m_plainTextEdit = nullptr;
    bool m_gorootSourceReadOnly;
    QMenu *m_navigationMenu;
    QAction *m_findInfoAct;
    QAction *m_jumpDeclAct;
    QAction *m_findUseAct;
    QAction *m_renameSymbolAct;
    QAction *m_viewGodocAct;
    QAction *m_goAddTagsAct;
    QAction *m_goRemoveTagAct;
    GoAddTagsDialog  *m_addTagsDlg;
    GoRemoveTagsDialog *m_removeTagsDlg;
};

#endif // GOLANGEDIT_H
