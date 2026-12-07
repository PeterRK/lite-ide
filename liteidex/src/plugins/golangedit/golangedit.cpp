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
#include "processex/processex.h"
#include "goaddtagsdialog.h"
#include "goremovetagsdialog.h"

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
    QObject(parent), m_liteApp(app), m_gorootSourceReadOnly(false)
{
    LiteApi::IActionContext *actionContext = m_liteApp->actionManager()->getActionContext(this,"GolangEdit");

    m_viewGodocAct = new QAction(tr("View import package use godoc"),this);
    actionContext->regAction(m_viewGodocAct,"ViewGodoc","");

    m_findInfoAct = new QAction(tr("View Expression Information"),this);
    actionContext->regAction(m_findInfoAct,"ViewInfo","CTRL+SHIFT+I;F1");

    m_jumpDeclAct = new QAction(tr("Jump to Declaration"),this);
    actionContext->regAction(m_jumpDeclAct,"JumpToDeclaration","CTRL+SHIFT+J;F2");

    m_findUseAct = new QAction(tr("Find Usages"),this);
    actionContext->regAction(m_findUseAct,"FindUsages","CTRL+SHIFT+U");

    m_renameSymbolAct = new QAction(tr("Rename Symbol Under Cursor"),this);
    actionContext->regAction(m_renameSymbolAct,"RenameSymbol","CTRL+SHIFT+R");

    auto *find = app->actionManager()->loadMenu(ID_MENU_FIND);
    m_navigationMenu = find->addMenu(QCoreApplication::translate("OptionsBrowser", "Go Navigation"));
    m_navigationMenu->menuAction()->setVisible(false);
    m_navigationMenu->addActions({m_jumpDeclAct, m_findUseAct});
    auto *implementation = app->actionManager()->actionContextForName("Gopls")->actionInfo("Implementation");
    m_navigationMenu->addAction(implementation->action);
    m_navigationMenu->addActions({m_findInfoAct, m_viewGodocAct});
    connect(m_navigationMenu, &QMenu::aboutToShow, this, &GolangEdit::aboutToShowContextMenu);

    m_envManager = LiteApi::getEnvManager(m_liteApp);
    if (m_envManager) {
        connect(m_envManager,SIGNAL(currentEnvChanged(LiteApi::IEnv*)),this,SLOT(currentEnvChanged(LiteApi::IEnv*)));
    }

    connect(m_liteApp->editorManager(),SIGNAL(editorCreated(LiteApi::IEditor*)),this,SLOT(editorCreated(LiteApi::IEditor*)));
    connect(m_liteApp->editorManager(),SIGNAL(currentEditorChanged(LiteApi::IEditor*)),this,SLOT(currentEditorChanged(LiteApi::IEditor*)));

    connect(m_viewGodocAct,SIGNAL(triggered()),this,SLOT(editorViewGodoc()));
    connect(m_liteApp->optionManager(),SIGNAL(applyOption(QString)),this,SLOT(applyOption(QString)));


    m_goAddTagsAct = new QAction(tr("Add Tags To Struct Field"),this);
    actionContext->regAction(m_goAddTagsAct,"GoAddTags","");
    connect(m_goAddTagsAct,SIGNAL(triggered()),this,SLOT(goAddTags()));

    m_goRemoveTagAct = new QAction(tr("Remove Tags From Struct Field"),this);
    actionContext->regAction(m_goRemoveTagAct,"GoRemoveTags","");
    connect(m_goRemoveTagAct,SIGNAL(triggered()),this,SLOT(goRemoveTags()));

    m_addTagsDlg = 0;
    m_removeTagsDlg = 0;

    this->applyOption(OPTION_GOLANGEDIT);

    connect(m_liteApp, &LiteApi::IApplication::loaded, this, [this] {
        auto bind = [this](QAction *entry, const char *name) {
            auto *action = LiteApi::findExtensionObject<QAction*>(m_liteApp, name);
            entry->setEnabled(action && action->isEnabled());
            if (action) {
                connect(entry, &QAction::triggered, action, &QAction::trigger);
                connect(action, &QAction::changed, entry, [entry, action] { entry->setEnabled(action->isEnabled()); });
            }
        };
        bind(m_jumpDeclAct, "LiteApi.GoplsDefinitionAction");
        bind(m_findInfoAct, "LiteApi.GoplsHoverAction");
        bind(m_findUseAct, "LiteApi.GoplsReferencesAction");
        bind(m_renameSymbolAct, "LiteApi.GoplsRenameAction");
    });
    currentEnvChanged(nullptr);
}

void GolangEdit::currentEnvChanged(LiteApi::IEnv *)
{
    QProcessEnvironment env = LiteApi::getGoEnvironment(m_liteApp);
    const bool hasTagTool = !FileUtil::lookupGoBin("gomodifytags", m_liteApp, env, true).isEmpty();
    for (auto *action : {m_goAddTagsAct, m_goRemoveTagAct}) {
        action->setVisible(hasTagTool);
        action->setEnabled(hasTagTool);
    }
}

void GolangEdit::applyOption(const QString &option)
{
    if (option != OPTION_GOLANGEDIT) {
        return;
    }
    bool gorootSourceReadOnly = m_liteApp->settings()->value(GOLANGEDIT_GOROOTSOURCEREADONLY,false).toBool();
    if (gorootSourceReadOnly != m_gorootSourceReadOnly) {
        m_gorootSourceReadOnly = gorootSourceReadOnly;
        QProcessEnvironment env = LiteApi::getGoEnvironment(m_liteApp);
        QString goroot = env.value("GOROOT");
        if (!goroot.isEmpty()) {
            foreach (LiteApi::IEditor *editor, m_liteApp->editorManager()->editorList()) {
                if (!editor) {
                    continue;
                }
                QString filePath = editor->filePath();
                if (filePath.isEmpty()) {
                    continue;
                }
                if (QDir::fromNativeSeparators(filePath).startsWith(QDir::fromNativeSeparators(goroot))) {
                    editor->setReadOnly(m_gorootSourceReadOnly);
                }
            }
        }
    }
}

void GolangEdit::editorCreated(LiteApi::IEditor *editor)
{
    if (!editor) {
        return;
    }
    if (m_gorootSourceReadOnly) {
        QString path = editor->filePath();
        if ( !path.isEmpty()) {
            QProcessEnvironment env = LiteApi::getGoEnvironment(m_liteApp);
            QString goroot = env.value("GOROOT");
            if (!goroot.isEmpty()) {
                if (QDir::fromNativeSeparators(path).startsWith(QDir::fromNativeSeparators(goroot))) {
                    editor->setReadOnly(true);
                }
            }
        }
    }
    if (editor->mimeType() != "text/x-gosrc") {
        return;
    }

    if (auto *menu = LiteApi::getEditMenu(editor)) {
        menu->addSeparator();
        auto *refactor = menu->addMenu(tr("Refactor"));
        auto *imports = m_liteApp->actionManager()->actionContextForName("Gopls")->actionInfo("OrganizeImports");
        refactor->addActions({m_renameSymbolAct, imports->action, m_goAddTagsAct, m_goRemoveTagAct});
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
    if (!editor || editor->mimeType() != "text/x-gosrc") {
        editor = nullptr;
    }
    m_navigationMenu->menuAction()->setVisible(editor != nullptr);
    m_editor = LiteApi::getLiteEditor(editor);
    m_plainTextEdit = LiteApi::getPlainTextEdit(editor);
}

QString parserImport(const QString &text,int &start, int &end)
{
    QString sep = "\"";
    start = text.indexOf(sep);
    end = -1;
    if (start < 0) {
        sep = "`";
        start = text.indexOf(sep);
    }
    if (start >= 0) {
        end = text.indexOf(sep,start+1);
        if (end > 0) {
            return text.mid(start+1,end-start-1);
        }
    }
    return QString();
}

QString parser_import(const QString &text)
{
    int start = -1;
    int end = -1;
    return parserImport(text,start,end);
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
    QString pkg = parser_import(cursor.block().text());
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

QString GolangEdit::getGoModifyTagsInfo() const
{
    QString text;
    QString fileName = QFileInfo(m_editor->filePath()).fileName();
    QTextCursor cursor = m_plainTextEdit->textCursor();
    if (cursor.hasSelection()) {
        int start = cursor.selectionStart();
        int end = cursor.selectionEnd();
        int line1 = cursor.document()->findBlock(start).blockNumber()+1;
        int line2 = cursor.document()->findBlock(end).blockNumber()+1;
        if (line1 == line2) {
            text = QString("gomodifytags -file %1 -line %2").arg(fileName).arg(line1);
        } else {
            text = QString("gomodifytags -file %1 -line %2,%3").arg(fileName).arg(line1).arg(line2);
        }
    } else {
        text = QString("gomodifytags -file %1 -offset %2 (Inside a valid structure under the cursor)").arg(fileName).arg(m_editor->utf8Position(true));
    }
    return text;
}

void GolangEdit::execGoModifyTags(const QString &args)
{
    if (args.isEmpty()) {
        return;
    }
    QProcessEnvironment env = LiteApi::getGoEnvironment(m_liteApp);
    QString cmd = FileUtil::lookupGoBin("gomodifytags",m_liteApp,env,true);
    if (cmd.isEmpty()) {
         m_liteApp->appendLog("GolangEdit","Could not find gomodifytags (hint: is gomodifytags installed?)",true);
         return;
    }
    QFileInfo info(m_editor->filePath());
    Process process(this);
    process.setProcessEnvironment(env);
    process.setWorkingDirectory(info.path());
    QStringList commandArguments{"-file", info.fileName()};
    QTextCursor cursor = m_plainTextEdit->textCursor();
    if (cursor.hasSelection()) {
        int start = cursor.selectionStart();
        int end = cursor.selectionEnd();
        int line1 = cursor.document()->findBlock(start).blockNumber()+1;
        int line2 = cursor.document()->findBlock(end).blockNumber()+1;
        commandArguments << "-line";
        if (line1 == line2) {
            commandArguments << QString::number(line1);
        } else {
            commandArguments << QString("%1,%2").arg(line1).arg(line2);
        }
    } else {
        commandArguments << "-offset" << QString::number(m_editor->utf8Position(true));
    }
    commandArguments.append(QProcess::splitCommand(args));
    process.start(cmd, commandArguments);
    if (!process.waitForStarted(30000)) {
        m_liteApp->appendLog("GolangEdit","wait for gomodifytags started timeout",true);
        return;
    }
    if (!process.waitForFinished(30000)) {
        process.kill();
        m_liteApp->appendLog("GolangEdit","wait for gomodifytags finished timeout",true);
        return;
    }
    int code = process.exitCode();
    if (code != 0) {
        QByteArray error = process.readAllStandardError();
        m_liteApp->appendLog("GolangEdit",QString("gomodifytags exit code %1, %2").arg(code).arg(QString::fromUtf8(error)),true);
        return;
    }
    QByteArray data = process.readAllStandardOutput();
    if (data.isEmpty()) {
        return;
    }
    m_editor->loadTextUseDiff(QString::fromUtf8(data));
}

void GolangEdit::goAddTags()
{
    if (!m_editor || !m_plainTextEdit) {
        return;
    }
    if (m_editor->isModified()) {
        m_liteApp->editorManager()->saveEditor(m_editor);
    }
    if (!m_addTagsDlg) {
        m_addTagsDlg = new GoAddTagsDialog(m_liteApp->mainWindow());
    }
    m_addTagsDlg->setInfo(getGoModifyTagsInfo());
    if (m_addTagsDlg->exec() != QDialog::Accepted) {
        return;
    }
    QString args = m_addTagsDlg->arguments();
    if (args.isEmpty()) {
        return;
    }
    execGoModifyTags(args);
}

void GolangEdit::goRemoveTags()
{
    if (!m_editor || !m_plainTextEdit) {
        return;
    }
    if (m_editor->isModified()) {
        m_liteApp->editorManager()->saveEditor(m_editor);
    }
    if (!m_removeTagsDlg) {
        m_removeTagsDlg = new GoRemoveTagsDialog(m_liteApp->mainWindow());
    }
    m_removeTagsDlg->setInfo(getGoModifyTagsInfo());
    if (m_removeTagsDlg->exec() != QDialog::Accepted) {
        return;
    }
    QString args = m_removeTagsDlg->arguments();
    if (args.isEmpty()) {
        return;
    }
    execGoModifyTags(args);
}

