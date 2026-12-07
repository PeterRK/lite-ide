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
// Module: sidewindowstyle.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "sidewindowstyle.h"
#include "liteapp_global.h"
#include "liteapi/liteids.h"
#include <QLabel>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTimer>
#include <QTabBar>
#include <utility>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

namespace {
void addPanelControls(QToolBar *bar, const QList<QAction *> &controls)
{
    for (auto *action : controls) {
        bar->addAction(action);
        if (action->menu()) {
            if (auto *button = qobject_cast<QToolButton *>(bar->widgetForAction(action)))
                button->setPopupMode(QToolButton::InstantPopup);
        }
    }
}

QAction *hideButton(QToolBar *bar)
{
    return bar->addAction(QIcon("icon:images/hidetool.png"),
                          QCoreApplication::translate("BaseDockWidget", "Hide Tool Window"));
}

constexpr auto left = Qt::LeftDockWidgetArea;
constexpr auto right = Qt::RightDockWidgetArea;
constexpr auto bottom = Qt::BottomDockWidgetArea;

// QTabBar emits tabBarClicked for secondary clicks too. Opening a context
// menu on an inactive tab must not activate it (a terminal may start a shell).
class SideTabs final : public QTabBar
{
public:
    using QTabBar::QTabBar;
protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            QTabBar::mousePressEvent(event);
    }
    void keyPressEvent(QKeyEvent *event) override
    {
        const int previous = currentIndex();
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space) {
            emit tabBarClicked(previous);
            return;
        }
        QTabBar::keyPressEvent(event);
        if (currentIndex() != previous) emit tabBarClicked(currentIndex());
    }
};

QString selectionKey(Qt::DockWidgetArea area)
{
    return "liteapp/panelSelection/" + QString::number(area);
}

QString extentKey(Qt::DockWidgetArea area)
{
    return "liteapp/panelExtent/" + QString::number(area);
}

Qt::DockWidgetArea savedArea(QSettings *settings, const QString &id, Qt::DockWidgetArea home)
{
    QString prefix = "liteapp/panelArea/";
    if (!settings->contains(selectionKey(bottom)) && !settings->contains("liteapp/activeOutput")) {
        prefix = settings->value("LiteApp/WindowStyle").toString() == "splitter" ? "split_area/" : "sidebar_area/";
    }
    const auto area = Qt::DockWidgetArea(settings->value(prefix + id, home).toInt());
    if (area == Qt::TopDockWidgetArea) return bottom;
    return area == left || area == right || area == bottom ? area : home;
}
}

SideWindowStyle::SideWindowStyle(LiteApi::IApplication *app, QMainWindow *window)
    : IWindowStyle(window), m_app(app), m_window(window)
{
    auto *editor = window->takeCentralWidget();
    auto *center = new QWidget(window);
    auto *workspace = new QHBoxLayout(center);
    workspace->setContentsMargins(0, 0, 0, 0);
    workspace->setSpacing(0);
    auto *column = new QVBoxLayout;
    column->setSpacing(0);
    column->addWidget(editor, 1);
    workspace->addLayout(column, 1);
    window->setCentralWidget(center);

    for (auto area : {left, right, bottom}) {
        auto &region = m_regions[area];
        region.dock = new QDockWidget(window);
        // Preserve the dock names used by QMainWindow's existing size records.
        region.dock->setObjectName(area == left ? "side_dock_x_Folders" :
                                   area == right ? "side_dock_x_AiAssistant" : "side_dock_8");
        region.dock->setAllowedAreas(area);
        region.dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
        auto *body = new QWidget(region.dock);
        region.body = new QVBoxLayout(body);
        region.body->setContentsMargins(0, 0, 0, 0);
        region.dock->setWidget(body);
        region.header = new QToolBar;
        region.header->setIconSize(QSize(16, 16));
        if (area == bottom) {
            auto *empty = new QWidget(region.dock);
            empty->setFixedHeight(0);
            region.dock->setTitleBarWidget(empty);
            region.header->setObjectName("outputSelector");
            column->addWidget(region.header);
            auto *space = new QWidget(region.header);
            space->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
            region.spacer = region.header->addWidget(space);
        } else {
            region.header->setObjectName("toolWindowHeader");
            region.dock->setTitleBarWidget(region.header);
            region.title = new QLabel(region.header);
            region.title->setObjectName("toolWindowTitle");
            region.title->setContentsMargins(6, 0, 2, 0);
            region.title->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
            region.header->addWidget(region.title);
            auto *tabs = new SideTabs(center);
            tabs->setObjectName(area == left ? "leftPanelTabs" : "rightPanelTabs");
            tabs->setShape(area == left ? QTabBar::RoundedWest : QTabBar::RoundedEast);
            tabs->setExpanding(false);
            workspace->insertWidget(area == left ? 0 : workspace->count(), tabs, 0, Qt::AlignTop);
            region.tabs = tabs;
            connect(tabs, &QTabBar::tabBarClicked, this, [tabs](int index) {
                if (auto *action = tabs->tabData(index).value<QAction *>()) action->trigger();
            });
            tabs->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(tabs, &QWidget::customContextMenuRequested, this, [this, tabs](const QPoint &pos) {
                showMoveMenu(tabs->tabData(tabs->tabAt(pos)).value<QAction *>(), tabs->mapToGlobal(pos));
            });
        }
        region.hide = hideButton(region.header);
        connect(region.hide, &QAction::triggered, this, [this, area] {
            if (auto *action = m_regions[area].selected) action->setChecked(false);
        });
        auto *header = region.header;
        header->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(header, &QWidget::customContextMenuRequested, this, [this, area, header](const QPoint &pos) {
            auto *action = header->actionAt(pos);
            showMoveMenu(m_panels.contains(action) ? action : m_regions[area].selected, header->mapToGlobal(pos));
        });
        window->addDockWidget(area, region.dock);
        region.dock->hide();
        updateSelector(area);
    }
}

void SideWindowStyle::createToolWindowMenu()
{
    m_sideMenu = m_app->actionManager()->loadMenu(ID_MENU_VIEW);
    m_outputMenu = m_app->actionManager()->loadMenu(ID_MENU_OUTPUT);
    if (m_sideMenu) {
        auto *reset = m_sideMenu->addAction(tr("Restore Default Layout"), this, &SideWindowStyle::resetLayout);
        reset->setObjectName("restoreDefaultPanelLayout");
    }
}

QAction *SideWindowStyle::addToolWindow(LiteApi::IApplication *app, Qt::DockWidgetArea area,
                                        QWidget *widget, const QString &id, const QString &title,
                                        bool, QList<QAction *> controls, QList<QWidget *> widgets)
{
    if (!m_regions.contains(area)) area = bottom;
    auto *action = new QAction(title, this);
    action->setCheckable(true);
    action->setObjectName(id);
    for (auto *control : widgets) {
        auto *item = new QWidgetAction(action);
        item->setDefaultWidget(control);
        controls.append(item);
    }
    m_panels.insert(action, {widget, area, Qt::NoDockWidgetArea, controls});
    m_order.append(action);
    placePanel(action, savedArea(app->settings(), id, area));
    connect(action, &QAction::toggled, this, [this, action](bool checked) { selectPanel(action, checked); });
    connect(action, &QAction::changed, this, [this, action] { updateSelector(m_panels[action].area); });
    if (area == bottom && m_outputMenu) m_outputMenu->addAction(action);
    if (area != bottom && m_sideMenu) m_sideMenu->insertAction(m_outputMenu->menuAction(), action);
    int index = 0;
    for (const auto &panel : std::as_const(m_panels))
        if ((panel.home == bottom) == (area == bottom)) ++index;
    if (index <= 9 && app->settings()->value(LITEAPP_TOOLWINDOW_SHORTCUTS, true).toBool()) {
        QString prefix = area == bottom ? (LiteApi::UseMacShortcuts ? "Ctrl+Meta+" : "Ctrl+Shift+") : "Ctrl+Alt+";
        app->actionManager()->getActionContext(app, "App")->regAction(action, "ToolWindow_" + id,
                                                                      prefix + QString::number(index));
    }
    if (!m_restored && area == left) action->setChecked(true);
    if (m_restored) {
        // The assistant can register after startup. Let its owner connect first.
        QTimer::singleShot(0, action, [this, action] {
            const auto area = m_panels[action].area;
            if (!m_regions[area].selected && action->isVisible() &&
                m_app->settings()->value(selectionKey(area)).toString() == action->objectName())
                action->setChecked(true);
        });
    }
    return action;
}

void SideWindowStyle::updateSelector(Qt::DockWidgetArea area)
{
    auto &region = m_regions[area];
    region.hide->setVisible(region.selected);
    int visible = 0;
    for (int i = 0; i < region.actions.size(); ++i) {
        auto *action = region.actions.at(i);
        if (action->isVisible()) ++visible;
        if (region.tabs) {
            region.tabs->setTabVisible(i, action->isVisible());
            region.tabs->setTabEnabled(i, action->isEnabled());
            region.tabs->setTabToolTip(i, action->toolTip());
            if (action == region.selected) region.tabs->setCurrentIndex(i);
        }
    }
    if (region.tabs) region.tabs->setVisible(visible > 1 || (visible == 1 && !region.selected));
    else region.header->setVisible(visible > 0);
}

void SideWindowStyle::placePanel(QAction *action, Qt::DockWidgetArea area)
{
    auto &panel = m_panels[action];
    if (panel.area == area) return;
    if (panel.area != Qt::NoDockWidgetArea) {
        auto &old = m_regions[panel.area];
        const int index = old.actions.indexOf(action);
        old.actions.removeAt(index);
        if (old.tabs) old.tabs->removeTab(index);
        else old.header->removeAction(action);
        updateSelector(panel.area);
    }
    panel.area = area;
    auto &region = m_regions[area];
    // Registration order also restores the default tab order after a reset.
    int index = 0;
    for (auto *entry : m_order) {
        if (entry == action) break;
        if (m_panels[entry].area == area) ++index;
    }
    if (region.tabs) {
        region.tabs->insertTab(index, action->text());
        region.tabs->setTabData(index, QVariant::fromValue(action));
    } else {
        region.header->insertAction(region.actions.value(index, region.spacer), action);
    }
    region.actions.insert(index, action);
    panel.widget->hide();
    panel.widget->setParent(region.dock->widget());
    updateSelector(area);
}

void SideWindowStyle::selectPanel(QAction *action, bool checked)
{
    const auto &panel = m_panels[action];
    auto &region = m_regions[panel.area];
    if (checked && region.selected == action) return;
    if (!checked && region.selected != action) return;
    if (checked && region.selected) region.selected->setChecked(false);
    region.selected = checked ? action : nullptr;
    if (checked) {
        region.body->addWidget(panel.widget);
        panel.widget->show();
        region.header->removeAction(region.hide);
        addPanelControls(region.header, panel.controls);
        region.header->addAction(region.hide);
        if (region.title) region.title->setText(action->text());
        region.dock->setWindowTitle(action->text());
    } else {
        if (region.dock->isVisible())
            region.extent = region.tabs ? region.dock->width() : region.dock->height();
        for (auto *control : panel.controls) region.header->removeAction(control);
        region.body->removeWidget(panel.widget);
        panel.widget->hide();
    }
    region.dock->setVisible(checked);
    updateSelector(panel.area);
    if (checked && region.extent > 0)
        m_window->resizeDocks({region.dock}, {region.extent}, region.tabs ? Qt::Horizontal : Qt::Vertical);
}

void SideWindowStyle::moveToolWindow(QAction *action, Qt::DockWidgetArea area)
{
    if (!m_panels.contains(action) || !m_regions.contains(area) || m_panels[action].area == area) return;
    const bool selected = action->isChecked();
    if (selected) selectPanel(action, false);
    placePanel(action, area);
    if (selected) selectPanel(action, true);
}

void SideWindowStyle::showMoveMenu(QAction *action, const QPoint &position)
{
    if (!action || !action->isVisible()) return;
    QMenu menu(m_window);
    const auto current = m_panels[action].area;
    for (auto area : {left, right, bottom}) {
        if (area == current) continue;
        const auto label = area == left ? tr("Move to Left") : area == right ? tr("Move to Right") : tr("Move to Bottom");
        menu.addAction(label, this, [this, action, area] { moveToolWindow(action, area); })->setData(int(area));
    }
    menu.exec(position);
}

QAction *SideWindowStyle::findToolWindow(QWidget *widget)
{
    for (auto it = m_panels.cbegin(); it != m_panels.cend(); ++it)
        if (it->widget == widget) return it.key();
    return nullptr;
}

void SideWindowStyle::removeToolWindow(QAction *action)
{
    if (!m_panels.contains(action)) return;
    action->setChecked(false);
    auto &panel = m_panels[action];
    auto &region = m_regions[panel.area];
    const int index = region.actions.indexOf(action);
    region.actions.removeAt(index);
    if (region.tabs) region.tabs->removeTab(index);
    else region.header->removeAction(action);
    panel.widget->setParent(nullptr);
    updateSelector(panel.area);
    m_hiddenPanels.removeAll(action);
    m_order.removeAll(action);
    m_panels.remove(action);
    delete action;
}

void SideWindowStyle::saveToolState() const
{
    auto *settings = m_app->settings();
    for (auto *action : m_order)
        settings->setValue("liteapp/panelArea/" + action->objectName(), int(m_panels[action].area));
    for (auto it = m_regions.cbegin(); it != m_regions.cend(); ++it) {
        settings->setValue(selectionKey(it.key()), it->selected ? it->selected->objectName() : QString());
        int extent = it->extent;
        if (it->selected && it->dock->isVisible()) extent = it->tabs ? it->dock->width() : it->dock->height();
        settings->setValue(extentKey(it.key()), extent);
    }
    settings->remove("liteapp/hiddenSidePanels");
    settings->remove("side_side_hide");
    settings->remove("split_side_hide");
}

void SideWindowStyle::restoreToolsState()
{
    auto *settings = m_app->settings();
    for (auto *action : m_order) {
        const auto &panel = m_panels[action];
        const auto target = savedArea(settings, action->objectName(), panel.home);
        if (panel.area != target) {
            action->setChecked(false);
            placePanel(action, target);
        }
    }
    const bool legacySplit = !settings->contains(selectionKey(bottom)) && !settings->contains("liteapp/activeOutput") &&
                             settings->value("LiteApp/WindowStyle").toString() == "splitter";
    const bool legacySidesHidden = settings->value(legacySplit ? "split_side_hide" : "side_side_hide").toBool();
    QMap<Qt::DockWidgetArea, QAction *> selected;
    for (auto *action : m_order) {
        const auto panel = m_panels[action];
        const auto id = action->objectName();
        const auto key = selectionKey(panel.area);
        bool checked;
        if (settings->contains(key)) checked = settings->value(key).toString() == id;
        else if (panel.area != bottom && legacySidesHidden) checked = false;
        else if (legacySplit) checked = settings->value("split_check/" + id, panel.home == left).toBool();
        else if (panel.area == bottom) {
            const auto fallback = m_regions[bottom].dock->isHidden() ? "" : "BuildOutput";
            checked = settings->value("liteapp/activeOutput", fallback).toString() == id;
        } else checked = !m_regions[panel.area].dock->isHidden();
        if (checked && action->isVisible() && !selected.contains(panel.area)) selected[panel.area] = action;
    }
    m_hiddenPanels.clear();
    for (auto area : {left, right, bottom}) {
        auto &region = m_regions[area];
        if (region.dock->isFloating()) region.dock->setFloating(false);
        if (m_window->dockWidgetArea(region.dock) != area) m_window->addDockWidget(area, region.dock);
        if (region.selected && region.selected != selected.value(area)) region.selected->setChecked(false);
        region.extent = settings->value(extentKey(area)).toInt();
        if (auto *action = selected.value(area)) action->setChecked(true);
        region.dock->setVisible(region.selected);
        updateSelector(area);
        if (region.selected && region.extent > 0)
            m_window->resizeDocks({region.dock}, {region.extent}, region.tabs ? Qt::Horizontal : Qt::Vertical);
    }
    m_restored = true;
    updateConer();
}

void SideWindowStyle::resetLayout()
{
    m_hiddenPanels.clear();
    auto *settings = m_app->settings();
    settings->remove("liteapp/panelArea");
    settings->remove("liteapp/panelSelection");
    for (auto *action : m_order) {
        action->setChecked(false);
        placePanel(action, m_panels[action].home);
    }
    m_regions[left].extent = m_window->width() / 4;
    m_regions[right].extent = m_window->width() / 3;
    m_regions[bottom].extent = m_window->height() / 3;
    for (auto *action : m_order)
        if (m_panels[action].home == left && action->isVisible()) action->setChecked(true);
    saveToolState();
}

void SideWindowStyle::updateConer()
{
    m_window->setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    m_window->setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
}

void SideWindowStyle::hideAllToolWindows()
{
    m_hiddenPanels.clear();
    for (auto &region : m_regions) {
        if (region.selected) {
            m_hiddenPanels.append(region.selected);
            region.selected->setChecked(false);
        }
    }
}

void SideWindowStyle::showOrHideToolWindow()
{
    for (const auto &region : std::as_const(m_regions)) {
        if (region.selected) {
            hideAllToolWindows();
            return;
        }
    }
    for (auto *action : std::exchange(m_hiddenPanels, {}))
        if (action->isVisible()) action->setChecked(true);
}

void SideWindowStyle::hideOutputWindow()
{
    if (auto *action = m_regions[bottom].selected) action->setChecked(false);
}
