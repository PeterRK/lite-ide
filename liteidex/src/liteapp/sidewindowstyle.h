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
// Module: sidewindowstyle.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef SIDEWINDOWSTYLE_H
#define SIDEWINDOWSTYLE_H

#include "windowstyle.h"
#include <QDockWidget>
#include <QToolBar>

class QTabBar;
class QLabel;
class QVBoxLayout;

class SideWindowStyle : public IWindowStyle
{
    Q_OBJECT
public:
    SideWindowStyle(LiteApi::IApplication *app, QMainWindow *window);
    void createToolWindowMenu() override;
    QAction *addToolWindow(LiteApi::IApplication *app, Qt::DockWidgetArea area, QWidget *widget,
                           const QString &id, const QString &title, bool split,
                           QList<QAction *> actions, QList<QWidget *> widgets) override;
    void moveToolWindow(QAction *action, Qt::DockWidgetArea area) override;
    void removeToolWindow(QAction *action) override;
    QAction *findToolWindow(QWidget *widget) override;
    void saveToolState() const override;
    void restoreToolsState() override;
    void updateConer() override;
    void hideOutputWindow() override;
    void showOrHideToolWindow() override;
    void hideAllToolWindows() override;

private:
    struct Panel {
        QWidget *widget;
        Qt::DockWidgetArea home;
        Qt::DockWidgetArea area;
        QList<QAction *> controls;
    };
    struct Region {
        QDockWidget *dock = nullptr;
        QToolBar *header = nullptr;
        QVBoxLayout *body = nullptr;
        QAction *hide = nullptr;
        QAction *spacer = nullptr;
        QLabel *title = nullptr;
        QTabBar *tabs = nullptr;
        QList<QAction *> actions;
        QAction *selected = nullptr;
        int extent = 0;
    };
    void placePanel(QAction *action, Qt::DockWidgetArea area);
    void selectPanel(QAction *action, bool checked);
    void updateSelector(Qt::DockWidgetArea area);
    void showMoveMenu(QAction *action, const QPoint &position);
    void resetLayout();

    LiteApi::IApplication *m_app;
    QMainWindow *m_window;
    QMap<Qt::DockWidgetArea, Region> m_regions;
    QMenu *m_sideMenu = nullptr;
    QMenu *m_outputMenu = nullptr;
    QMap<QAction *, Panel> m_panels;
    QList<QAction *> m_order;
    bool m_restored = false;
    QList<QAction *> m_hiddenPanels;
};
#endif
