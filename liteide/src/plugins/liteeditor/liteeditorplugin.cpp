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
// Module: liteeditorplugin.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "liteeditorplugin.h"
#include <QActionGroup>
#include "liteeditorfilefactory.h"
#include "liteeditor.h"
#include "liteapi/liteids.h"
#include "liteeditoroptionfactory.h"
#include "liteeditor_global.h"
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end


LiteEditorPlugin::LiteEditorPlugin()
{
}

bool LiteEditorPlugin::load(LiteApi::IApplication *app)
{
    m_liteApp = app;
    QString style = app->settings()->value(EDITOR_STYLE,"default.xml").toString();
    if (!style.isEmpty()) {
        QString styleFileName = app->resourcePath()+"/liteeditor/color/"+style;
        if (!QFileInfo(styleFileName).exists()) {
            if (style == "solarized-dark.xml" || style == "solarized-light.xml" || style == "detroit-future.xml") {
                style = style == "solarized-light.xml" ? "default.xml" : "one-dark.xml";
                app->settings()->setValue(EDITOR_STYLE, style);
            } else {
                style = "default.xml";
            }
            styleFileName = app->resourcePath()+"/liteeditor/color/"+style;
        }
        app->editorManager()->loadColorStyleScheme(styleFileName);
    }
    LiteEditorFileFactory *factory = new LiteEditorFileFactory(app,this);
    app->editorManager()->addFactory(factory);

    foreach(QString mime, app->editorManager()->mimeTypeList()) {
        if (mime.startsWith("text/") || mime.startsWith("application/")) {
            LiteApi::IMimeType *imt = app->mimeTypeManager()->findMimeType(mime);
            if (imt) {
                QString custom = app->settings()->value(EDITOR_CUSTOMEXTENSION+mime,"").toString();
                if (!custom.isEmpty()) {
                    imt->setCustomPatterns(custom.split(";"));
                }
            }
        }
    }

    app->optionManager()->addFactory(new LiteEditorOptionFactory(app,this));

#ifndef QT_NO_PRINTER
    auto *printMenu = app->actionManager()->loadMenu(ID_MENU_EXPORT);
    auto *printActions = new QActionGroup(printMenu);
    auto *editors = app->editorManager();
    auto *commands = app->actionManager()->getActionContext(this, "LiteEditor");
    const auto addPrintCommand = [&](const QString &id, const QString &label, const QString &icon,
                                     void (LiteEditor::*run)()) {
        auto *action = printMenu->addAction(QIcon(icon), label);
        printActions->addAction(action);
        commands->regAction(action, id, "");
        connect(action, &QAction::triggered, this, [editors, run] {
            if (auto *editor = qobject_cast<LiteEditor*>(LiteApi::getLiteEditor(editors->currentEditor()))) {
                (editor->*run)();
            }
        });
    };
    addPrintCommand("PrintDocument", LiteEditor::tr("Print..."), "icon:liteeditor/images/fileprint.png", &LiteEditor::filePrint);
    addPrintCommand("PrintPreview", LiteEditor::tr("Print Preview..."), "icon:liteeditor/images/fileprintpreview.png", &LiteEditor::filePrintPreview);
    addPrintCommand("ExportPdf", LiteEditor::tr("Export PDF..."), "icon:liteeditor/images/exportpdf.png", &LiteEditor::exportPdf);
    const auto updatePrintMenu = [printActions](LiteApi::IEditor *editor) {
        printActions->setVisible(qobject_cast<LiteEditor*>(LiteApi::getLiteEditor(editor)) != nullptr);
    };
    connect(editors, &LiteApi::IEditorManager::currentEditorChanged, printMenu, updatePrintMenu);
    updatePrintMenu(editors->currentEditor());
#endif

    m_toolBarAct = new QAction(tr("Edit ToolBar"),this);
    m_toolBarAct->setCheckable(true);
    m_toolBarAct->setChecked(m_liteApp->settings()->value(EDITOR_TOOLBAR_VISIBLE,true).toBool());
    app->actionManager()->insertViewMenu(LiteApi::ViewMenuToolBarPos,m_toolBarAct);
    connect(m_toolBarAct,SIGNAL(triggered(bool)),this,SLOT(editorToolBarVisibleChanged(bool)));

    m_navBarAct = new QAction(tr("Edit Navigation Bar"),this);
    m_navBarAct->setCheckable(true);
    m_navBarAct->setChecked(m_liteApp->settings()->value(EDITOR_NAVBAR_VISIBLE,true).toBool());
    app->actionManager()->insertViewMenu(LiteApi::ViewMenuToolBarPos,m_navBarAct);
    connect(m_navBarAct,SIGNAL(triggered(bool)),this,SLOT(editorNavigateVisibleChanged(bool)));

    return true;
}

void LiteEditorPlugin::editorToolBarVisibleChanged(bool b)
{
    m_liteApp->settings()->setValue(EDITOR_TOOLBAR_VISIBLE,b);
    m_liteApp->sendBroadcast("liteeditor",EDITOR_TOOLBAR_VISIBLE,b);
}

void LiteEditorPlugin::editorNavigateVisibleChanged(bool b)
{
    m_liteApp->settings()->setValue(EDITOR_NAVBAR_VISIBLE,b);
    m_liteApp->sendBroadcast("liteeditor",EDITOR_NAVBAR_VISIBLE,b);
}
