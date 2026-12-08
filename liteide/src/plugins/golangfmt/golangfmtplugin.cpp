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
// Module: golangfmtplugin.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "golangfmtplugin.h"
#include "golangfmt.h"
#include "golangfmtoptionfactory.h"
#include "liteeditorapi/liteeditorapi.h"
#include "fileutil/fileutil.h"

#include <QMenu>
#include <QAction>
#include <QFileInfo>
#include <QDir>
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

GolangFmtPlugin::GolangFmtPlugin()
    : m_fmt(0)
{
}

bool GolangFmtPlugin::load(LiteApi::IApplication *app)
{
    app->optionManager()->addFactory(new GolangFmtOptionFactory(app,this));

    m_fmt = new GolangFmt(app,this);
    m_gofmtAct = new QAction(QIcon("icon:golangfmt/images/gofmt.png"),tr("Format Code"),this);
    m_goimportsAct = new QAction(QIcon("icon:golangfmt/images/gofmt.png"),tr("Format Code (Adjusts Imports)"),this);
    m_goimportsAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);

    LiteApi::IActionContext *actionContext = app->actionManager()->getActionContext(this,"GoFmt");

    actionContext->regAction(m_gofmtAct,"Gofmt","Ctrl+I");
    actionContext->regAction(m_goimportsAct,"GoImports","Ctrl+Alt+I");
    connect(m_gofmtAct,SIGNAL(triggered()),m_fmt,SLOT(gofmt()));
    connect(m_goimportsAct,SIGNAL(triggered()),m_fmt,SLOT(goimports()));

    connect(app->editorManager(),SIGNAL(editorCreated(LiteApi::IEditor*)),this,SLOT(editorCreated(LiteApi::IEditor*)));

    return true;
}


void GolangFmtPlugin::editorCreated(LiteApi::IEditor *editor)
{
    if (!editor) {
        return;
    }
    if (editor->mimeType() != "text/x-gosrc") {
        return;
    }
    if (auto *menu = LiteApi::getEditMenu(editor)) {
        QAction *firstSubmenu = nullptr;
        for (auto *action : menu->actions()) {
            if (action->menu()) {
                firstSubmenu = action;
                break;
            }
        }
        menu->insertAction(firstSubmenu, m_gofmtAct);
        menu->insertSeparator(firstSubmenu);
    }
    editor->widget()->addAction(m_goimportsAct);
    if (auto *menu = LiteApi::getContextMenu(editor)) {
        menu->addSeparator();
        menu->addAction(m_gofmtAct);
    }
    LiteApi::ILiteEditor *ed = LiteApi::getLiteEditor(editor);
    if (ed) {
        ed->setEnableAutoIndentAction(false);
    }
}
