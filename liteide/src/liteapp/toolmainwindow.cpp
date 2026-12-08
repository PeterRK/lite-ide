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
// Module: toolmainwindow.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "toolmainwindow.h"
#include "sidewindowstyle.h"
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

ToolMainWindow::ToolMainWindow(QWidget *parent)
    : QMainWindow(parent)
{

}

ToolMainWindow::~ToolMainWindow()
{
    if (m_workspace) {
        delete m_workspace;
    }
}

void ToolMainWindow::createWorkspace(LiteApi::IApplication *app)
{
    m_workspace = new SideWindowStyle(app, this);
}

void ToolMainWindow::createToolWindowMenu()
{
    m_workspace->createToolWindowMenu();
}

QAction *ToolMainWindow::findToolWindow(QWidget *widget)
{
    return m_workspace->findToolWindow(widget);
}

QByteArray ToolMainWindow::saveState(int version) const
{
    m_workspace->saveToolState();
    return QMainWindow::saveState(version);
}

bool ToolMainWindow::restoreState(const QByteArray &state, int version)
{
    bool b = QMainWindow::restoreState(state,version);
    m_workspace->restoreToolsState();
    return b;
}

void ToolMainWindow::moveToolWindow(QAction *action, Qt::DockWidgetArea area)
{
    m_workspace->moveToolWindow(action, area);
}

void ToolMainWindow::removeToolWindow(QAction *action)
{
    m_workspace->removeToolWindow(action);
}

QAction *ToolMainWindow::addToolWindow(LiteApi::IApplication *app, Qt::DockWidgetArea area, QWidget *widget, const QString &id, const QString &title, bool split, QList<QAction*> widgetActions, QList<QWidget *> widgetList)
{
    return m_workspace->addToolWindow(app,area,widget,id,title,split,widgetActions,widgetList);
}

void ToolMainWindow::showOrHideToolWindow()
{
    m_workspace->showOrHideToolWindow();
}

void ToolMainWindow::hideOutputWindow()
{
    m_workspace->hideOutputWindow();
}

void ToolMainWindow::hideAllToolWindows()
{
    m_workspace->hideAllToolWindows();
}
