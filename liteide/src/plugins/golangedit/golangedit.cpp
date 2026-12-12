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
// Module: golangedit.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "golangedit.h"
#include "liteapi/liteids.h"
#include "golangtextlexer.h"
#include "golangedit_global.h"
#include "golangdocapi/golangdocapi.h"

#include <QMenu>
#include <QToolBar>
#include <QAction>
#include <QPlainTextEdit>
#include <QToolButton>

//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

GolangEdit::GolangEdit(LiteApi::IApplication *app, QObject *parent) :
    QObject(parent), m_liteApp(app)
{
    LiteApi::IActionContext *actionContext = m_liteApp->actionManager()->getActionContext(this,"GolangEdit");

    m_viewGodocAct = new QAction(tr("View Package Documentation"),this);
    actionContext->regAction(m_viewGodocAct,"ViewGodoc","");

    const auto registerNavigation = [this, actionContext](const char *extension, const QString &label,
                                                          const char *id, const char *shortcuts) {
        auto *action = LiteApi::findExtensionObject<QAction*>(m_liteApp, extension);
        action->setText(label);
        actionContext->regAction(action, id, shortcuts);
        return action;
    };
    m_findInfoAct = registerNavigation("LiteApi.GoplsHoverAction", tr("View Expression Information"),
                                       "ViewInfo", "");
    m_jumpDeclAct = registerNavigation("LiteApi.GoplsDefinitionAction", tr("Jump to Declaration"),
                                       "JumpToDeclaration", "F12");
    m_findUseAct = registerNavigation("LiteApi.GoplsReferencesAction", tr("Find Usages"),
                                      "FindUsages", "Shift+F12");
    m_renameSymbolAct = registerNavigation("LiteApi.GoplsRenameAction", tr("Rename Symbol Under Cursor"),
                                           "RenameSymbol", "");

    auto *find = app->actionManager()->loadMenu(ID_MENU_FIND);
    m_implementationAct = app->actionManager()->actionContextForName("Gopls")->actionInfo("Implementation")->action;
    find->addSeparator();
    find->addActions({m_jumpDeclAct, m_findUseAct, m_implementationAct, m_viewGodocAct});
    currentEditorChanged(app->editorManager()->currentEditor());

    connect(app->editorManager(), &LiteApi::IEditorManager::currentEditorChanged,
            this, &GolangEdit::currentEditorChanged);
    connect(app->editorManager(), &LiteApi::IEditorManager::editorCreated,
            this, &GolangEdit::editorCreated);
    connect(m_viewGodocAct, &QAction::triggered, this, &GolangEdit::editorViewGodoc);
}

void GolangEdit::editorCreated(LiteApi::IEditor *editor)
{
    if (!editor) return;
    if (editor->mimeType() != "text/x-gosrc") {
        return;
    }

    auto *imports = m_liteApp->actionManager()->actionContextForName("Gopls")->actionInfo("OrganizeImports");
    LiteApi::addLanguageEditActions(editor, {imports->action});
    if (auto *menu = LiteApi::getContextMenu(editor)) {
        menu->addAction(imports->action);
        auto *first = menu->actions().value(0);
        menu->insertActions(first, {m_jumpDeclAct, m_findUseAct, m_renameSymbolAct});
        menu->insertSeparator(first);
    }
    if (auto *goEditor = LiteApi::getLiteEditor(editor)) {
        goEditor->setTextLexer(new GolangTextLexer());
        connect(LiteApi::getPlainTextEdit(editor), &QPlainTextEdit::cursorPositionChanged,
                this, &GolangEdit::updatePackageAction);
    }
    QToolBar *toolBar = LiteApi::getEditToolBar(editor);
    if (toolBar) {
        toolBar->addSeparator();
        QToolButton *btn = new QToolButton(toolBar);
        btn->setDefaultAction(m_jumpDeclAct);
        btn->setIcon(QIcon("icon:liteeditor/images/goto.png"));
        toolBar->addWidget(btn);
    }
}

void GolangEdit::currentEditorChanged(LiteApi::IEditor *editor)
{
    if (!editor || editor->mimeType() != "text/x-gosrc") {
        editor = nullptr;
    }
    m_jumpDeclAct->setVisible(editor != nullptr);
    m_findUseAct->setVisible(editor != nullptr);
    m_implementationAct->setVisible(editor != nullptr);
    m_findInfoAct->setVisible(editor != nullptr);
    m_editor = LiteApi::getLiteEditor(editor);
    updatePackageAction();
}

static QString importPath(const QString &line)
{
    const QChar quote = line.contains('"') ? '"' : '`';
    const auto start = line.indexOf(quote);
    if (start < 0) return {};
    const auto end = line.indexOf(quote, start + 1);
    return end < 0 ? QString() : line.mid(start + 1, end - start - 1);
}

void GolangEdit::updatePackageAction()
{
    auto *lexer = LiteApi::getTextLexer(m_editor);
    m_viewGodocAct->setVisible(lexer && lexer->isInImport(m_editor->textCursor()));
}

void GolangEdit::editorViewGodoc()
{
    LiteApi::ITextLexer *textLexer = LiteApi::getTextLexer(m_editor);
    if (!textLexer) {
        return;
    }
    QTextCursor cursor = m_editor->textCursor();
    bool b = textLexer->isInImport(cursor);
    if (!b) {
        return;
    }
    QString pkg = importPath(cursor.block().text());
    if (pkg.isEmpty()) {
        return;
    }
    LiteApi::IGolangDoc *doc = LiteApi::getGolangDoc(m_liteApp);
    if (!doc) {
        return;
    }
    QUrl url;
    url.setScheme("pdoc");
    url.setPath(pkg);
    doc->openUrl(url);
    doc->activeBrowser();
}
