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
#include "fileutil/fileutil.h"

#include <QMenu>
#include <QToolBar>
#include <QAction>
#include <QApplication>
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
                                       "ViewInfo", "Ctrl+Shift+I;F1");
    m_jumpDeclAct = registerNavigation("LiteApi.GoplsDefinitionAction", tr("Jump to Declaration"),
                                       "JumpToDeclaration", "Ctrl+Shift+J;F2");
    m_findUseAct = registerNavigation("LiteApi.GoplsReferencesAction", tr("Find Usages"),
                                      "FindUsages", "Ctrl+Shift+U");
    m_renameSymbolAct = registerNavigation("LiteApi.GoplsRenameAction", tr("Rename Symbol Under Cursor"),
                                           "RenameSymbol", "Ctrl+Shift+R");

    auto *find = app->actionManager()->loadMenu(ID_MENU_FIND);
    m_navigationMenu = find->addMenu(QCoreApplication::translate("OptionsBrowser", "Go Navigation"));
    m_navigationMenu->menuAction()->setVisible(false);
    m_navigationMenu->addActions({m_jumpDeclAct, m_findUseAct});
    auto *implementation = app->actionManager()->actionContextForName("Gopls")->actionInfo("Implementation");
    m_navigationMenu->addAction(implementation->action);
    m_navigationMenu->addActions({m_findInfoAct, m_viewGodocAct});
    connect(m_navigationMenu, &QMenu::aboutToShow, this, &GolangEdit::aboutToShowContextMenu);

    connect(LiteApi::getEnvManager(app), &LiteApi::IEnvManager::currentEnvChanged,
            this, &GolangEdit::updateGoRoot);
    connect(app->editorManager(), &LiteApi::IEditorManager::currentEditorChanged,
            this, &GolangEdit::currentEditorChanged);
    connect(app->editorManager(), &LiteApi::IEditorManager::editorCreated,
            this, &GolangEdit::editorCreated);
    connect(m_viewGodocAct, &QAction::triggered, this, &GolangEdit::editorViewGodoc);
    connect(app->optionManager(), &LiteApi::IOptionManager::applyOption, this, &GolangEdit::applyOption);
    updateGoRoot();
}

void GolangEdit::applyOption(const QString &option)
{
    if (option == OPTION_GOLANGEDIT) updateGoRoot();
}

void GolangEdit::updateGoRoot()
{
    const QString root = LiteApi::readOnlyGoRoot(m_liteApp);
    if (m_readOnlyRoot == root) return;
    m_readOnlyRoot = root;
    for (auto *editor : m_liteApp->editorManager()->editorList()) {
        editor->setReadOnly(FileUtil::isUnderDirectory(editor->filePath(), root));
    }
}

void GolangEdit::editorCreated(LiteApi::IEditor *editor)
{
    if (!editor) return;
    if (FileUtil::isUnderDirectory(editor->filePath(), m_readOnlyRoot)) {
        editor->setReadOnly(true);
    }
    if (editor->mimeType() != "text/x-gosrc") {
        return;
    }

    if (auto *menu = LiteApi::getEditMenu(editor)) {
        auto *imports = m_liteApp->actionManager()->actionContextForName("Gopls")->actionInfo("OrganizeImports");
        menu->addActions({imports->action, m_renameSymbolAct});
    }
    if (auto *menu = LiteApi::getContextMenu(editor)) {
        auto *first = menu->actions().value(0);
        menu->insertActions(first, {m_jumpDeclAct, m_findUseAct, m_renameSymbolAct});
        menu->insertSeparator(first);
    }
    if (auto *goEditor = LiteApi::getLiteEditor(editor)) {
        goEditor->setTextLexer(new GolangTextLexer());
        //new go src for unix line end
        if (goEditor->document()->isEmpty()) {
            goEditor->setLineEndUnix(true);
        }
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
    if (editor && !m_readOnlyRoot.isEmpty()) {
        editor->setReadOnly(FileUtil::isUnderDirectory(editor->filePath(), m_readOnlyRoot));
    }
    if (!editor || editor->mimeType() != "text/x-gosrc") {
        editor = nullptr;
    }
    m_navigationMenu->menuAction()->setVisible(editor != nullptr);
    m_editor = LiteApi::getLiteEditor(editor);
}

static QString importPath(const QString &line)
{
    const QChar quote = line.contains('"') ? '"' : '`';
    const auto start = line.indexOf(quote);
    if (start < 0) return {};
    const auto end = line.indexOf(quote, start + 1);
    return end < 0 ? QString() : line.mid(start + 1, end - start - 1);
}

void GolangEdit::aboutToShowContextMenu()
{
    LiteApi::ITextLexer *textLexer = LiteApi::getTextLexer(m_editor);
    if (!textLexer) {
        return;
    }
    QTextCursor cursor = m_editor->textCursor();
    bool b = textLexer->isInImport(cursor);
    m_viewGodocAct->setVisible(b);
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
