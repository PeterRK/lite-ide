/**************************************************************************
** This file is part of LiteIDE
**
** Copyright (c) 2011-2017 LiteIDE. All rights reserved.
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
// Module: quickopenaction.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "quickopenaction.h"
#include <QStandardItem>
#include <QStandardItemModel>
#include <QModelIndex>
#include <QSortFilterProxyModel>
#include <QMenu>
#include <QSet>
#include <QMainWindow>
#include <QAction>
#include <QTimer>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

QuickOpenAction::QuickOpenAction(LiteApi::IApplication *app, QObject *parent)
    : LiteApi::IQuickOpen(parent), m_liteApp(app)
{
    m_model = new QStandardItemModel(this);
    m_proxyModel = new QSortFilterProxyModel(this);
    m_proxyModel->setSourceModel(m_model);
    m_proxyModel->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_proxyModel->setFilterKeyColumn(-1);
}

QString QuickOpenAction::id() const
{
    return "quickopen/command";
}

QString QuickOpenAction::info() const
{
    return tr("Show and Run Commands");
}

QString QuickOpenAction::placeholderText() const
{
    return QString();
}

void QuickOpenAction::activate()
{

}

QAbstractItemModel *QuickOpenAction::model() const
{
    return m_proxyModel;
}

QModelIndex QuickOpenAction::rootIndex() const
{
    return QModelIndex();
}

static QString makeTitle(const QString &id)
{
    return id[0].toUpper()+id.mid(1);
}

static QString makeMenuName(const QString &idMenu)
{
    if (idMenu.startsWith("menu/")) {
        return makeTitle(idMenu.mid(5));
    }
    return makeTitle(idMenu);
}

void QuickOpenAction::updateModel()
{
    m_model->clear();
    m_itemActionMap.clear();
    m_proxyModel->setFilterFixedString("");

    LiteApi::IActionManager *manager = m_liteApp->actionManager();
    QSet<QAction *> listed;
    const auto appendCommand = [&](QAction *action, const QString &group) {
        if (!action->isVisible() || !action->isEnabled() || action->isSeparator() ||
            action->menu() || listed.contains(action)) return;
        const QString id = action->data().toString();
        if (id.isEmpty()) return;
        listed.insert(action);
        auto *item = new QStandardItem(group.isEmpty() ? id : group + "." + id);
        auto *info = new QStandardItem(id == action->text() ? QString() : action->text());
        auto *shortcut = new QStandardItem(action->shortcut().toString(QKeySequence::NativeText));
        m_model->appendRow({item, info, shortcut});
        m_itemActionMap.insert(item, action);
    };
    foreach (QString idMenu, manager->menuList()) {
        if (idMenu == "menu/recent") {
            continue;
        }
        QMenu *menu = manager->loadMenu(idMenu);
        if (!menu) {
            continue;
        }
        QAction *menuAct = menu->menuAction();
        if (!menuAct || !menuAct->isVisible()) {
            continue;
        }
        QMenu *realMenu = menuAct->menu();
        if (!realMenu) {
            continue;
        }
        const QString group = makeMenuName(idMenu);
        for (auto *action : realMenu->actions()) {
            if (!action->isVisible() || !action->isEnabled()) continue;
            if (auto *submenu = action->menu()) {
                for (auto *child : submenu->actions()) appendCommand(child, group);
            } else {
                appendCommand(action, group);
            }
        }
    }
    for (auto *action : m_liteApp->mainWindow()->actions()) appendCommand(action, QString());
    if (auto *editor = m_liteApp->editorManager()->currentEditor()) {
        for (auto *action : editor->widget()->actions()) appendCommand(action, QString());
    }
}

QModelIndex QuickOpenAction::filterChanged(const QString &text)
{
    m_proxyModel->setFilterFixedString(text);

    for(int i = 0; i < m_proxyModel->rowCount(); i++) {
        QModelIndex index = m_proxyModel->index(i,0);
        QString name = index.data().toString();
        if (name.startsWith(text,Qt::CaseInsensitive)) {
            return index;
        }
    }
    if (m_proxyModel->rowCount() > 0)
        return m_proxyModel->index(0,0);
    return QModelIndex();
}

void QuickOpenAction::indexChanged(const QModelIndex &/*index*/)
{

}

bool QuickOpenAction::selected(const QString &/*text*/, const QModelIndex &index)
{
    if (!index.isValid()) {
        return false;
    }
    QModelIndex sourceIndex = m_proxyModel->mapToSource(index);
    QStandardItem *item = m_model->item(sourceIndex.row(),0);
    if (item) {
        QAction *act = m_itemActionMap.value(item);
        if (act) {
            QTimer::singleShot(1,act,SLOT(trigger()));
            return true;
        }
    }
    return false;
}

void QuickOpenAction::cancel()
{

}
