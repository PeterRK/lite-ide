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
// Module: liteappoption.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "settingsfile.h"
#include "liteappoption.h"
#include "liteapp.h"
#include "actionmanager.h"
#include "liteapp_global.h"
#include "ui_liteappoption.h"
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QStandardItemModel>
#include <QStandardItem>
#include <QFileDialog>
#include <QStandardPaths>
#include <QMessageBox>
#include <QSignalBlocker>
#include <utility>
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

LiteAppOption::LiteAppOption(LiteApi::IApplication *app,QObject *parent) :
    LiteApi::IOption(parent),
    m_liteApp(app),
    m_widget(new QWidget),
    ui(new Ui::LiteAppOption)
{
    ui->setupUi(m_widget);


    const QString &liteideTrPath = m_liteApp->resourcePath()+"/translations";
    QLocale eng(QLocale::English);
    ui->langComboBox->addItem(QLocale::languageToString(QLocale::English),eng.name());
    QDir dir(liteideTrPath);
    if (dir.exists()) {
        foreach (QFileInfo info,dir.entryInfoList(QStringList() << "liteide_*.qm")) {
            QString base = info.baseName();
            QLocale lc(base.right(base.length()-8));
            if (lc.name().isEmpty()) {
                continue;
            }
            QLocale::Language lang = lc.language();
            QString text = QString("%1 (%2)").arg(QLocale::languageToString(lang)).arg(lc.name());
            ui->langComboBox->addItem(text,lc.name());
        }
    }

    m_keysModel = new QStandardItemModel(0,5,this);
    m_keysModel->setHeaderData(0,Qt::Horizontal,tr("Command"));
    m_keysModel->setHeaderData(1,Qt::Horizontal,tr("Label"));
    m_keysModel->setHeaderData(2,Qt::Horizontal,tr("Shortcuts"));
    m_keysModel->setHeaderData(3,Qt::Horizontal,tr("NativeText"));
    m_keysModel->setHeaderData(4,Qt::Horizontal,tr("Standard"));
    ui->keysTreeView->setModel(m_keysModel);  
    ui->keysTreeView->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
#ifndef Q_OS_MAC
    ui->keysTreeView->header()->hideSection(3);
#endif

    const QString &liteQssPath = m_liteApp->resourcePath()+"/liteapp/qss";
    QDir qssDir(liteQssPath);
    if (qssDir.exists()) {
        foreach (QFileInfo info, qssDir.entryInfoList(QStringList() << "*.qss")) {
            ui->qssComboBox->addItem(info.fileName());
        }
    }

    connect(m_keysModel, &QStandardItemModel::itemChanged, this, &LiteAppOption::shortcutChanged);
    connect(ui->resetAllButton,SIGNAL(clicked()),this,SLOT(resetAllShortcuts()));
    connect(ui->resetButton,SIGNAL(clicked()),this,SLOT(resetShortcuts()));
    connect(ui->importButton,SIGNAL(clicked()),this,SLOT(importShortcuts()));
    connect(ui->exportButton,SIGNAL(clicked()),this,SLOT(exportShortcuts()));
    connect(ui->standardCheckBox, &QCheckBox::toggled, this, &LiteAppOption::updateShortcutRows);
    connect(ui->autoLoadLastSessionCheckBox,SIGNAL(toggled(bool)),this,SLOT(autoLoadLastSessionToggled(bool)));    
}

LiteAppOption::~LiteAppOption()
{
    delete m_widget;
    delete ui;
}

QWidget *LiteAppOption::widget()
{
    return m_widget;
}

QString LiteAppOption::name() const
{
    return "LiteApp";
}

QString LiteAppOption::mimeType() const
{
    return OPTION_LITEAPP;
}

void LiteAppOption::save()
{
    if (ui->storeLocalCheckBox->isEnabled()) {
        QSettings global(m_liteApp->resourcePath()+"/liteapp/config/global.ini",QSettings::IniFormat);
        const bool local = ui->storeLocalCheckBox->isChecked();
        if (local != global.value(LITEIDE_STORELOCAL, false).toBool()) {
            global.setValue(LITEIDE_STORELOCAL, local);
            global.sync();
            if (global.status() != QSettings::NoError)
                m_liteApp->appendLog("Settings", "Could not save " + global.fileName(), true);
        }
    }

    int index = ui->langComboBox->currentIndex();
    if (index >= 0 && index < ui->langComboBox->count()) {
        QString lc = ui->langComboBox->itemData(index).toString();
        m_liteApp->settings()->setValue(LITEAPP_LANGUAGE,lc);
    }



    //QString max = ui->maxRecentLineEdit->text();
    int max = ui->maxRecentFilesSpinBox->value();
    m_liteApp->settings()->setValue(LITEAPP_MAXRECENTFILES,max);
    max = ui->maxEditorCountSpinBox->value();
    m_liteApp->settings()->setValue(LITEAPP_MAXEDITORCOUNT,max);
    //bool b = ui->autoCloseProjecEditorsCheckBox->isChecked();
    bool b1 = ui->autoLoadLastSessionCheckBox->isChecked();
    m_liteApp->settings()->setValue(LITEAPP_AUTOLOADLASTSESSION,b1);
    bool b4 = ui->editorTabsClosableCheckBox->isChecked();
    m_liteApp->settings()->setValue(LITEAPP_EDITTABSCLOSABLE,b4);
    bool b5 = ui->startupReloadFilesCheckBox->isChecked();
    m_liteApp->settings()->setValue(LITEAPP_STARTUPRELOADFILES,b5);
//    bool b6 = ui->startupReloadFoldersCheckBox->isChecked();
//    m_liteApp->settings()->setValue(LITEAPP_STARTUPRELOADFOLDERS,b6);
    bool b7 = ui->fileWatcherAutoReloadCheckBox->isChecked();
    m_liteApp->settings()->setValue(LITEAPP_FILEWATCHERAUTORELOAD,b7);
    bool b8 = ui->editorTabsEnableWhellCheckBox->isChecked();
    m_liteApp->settings()->setValue(LITEAPP_EDITTABSENABLEWHELL,b8);

    bool toolwindowshortcuts = ui->toolWindowShortcutsCheckBox->isChecked();
    m_liteApp->settings()->setValue(LITEAPP_TOOLWINDOW_SHORTCUTS,toolwindowshortcuts);

    bool ext = ui->editorMouseExtNavigateCheckBox->isChecked();
    m_liteApp->settings()->setValue(LITEAPP_EDITORMOUSEEXTNAVIGATE,ext);

    int size = ui->buttonGroup->buttons().size();
    for (int i = 0; i < size; i++) {
        if (ui->buttonGroup->buttons().at(i)->isChecked()) {
            m_liteApp->settings()->setValue(LITEAPP_TOOLBARICONSIZE,i);
            break;
        }
    }

    QString qss = ui->qssComboBox->currentText();
    if (LiteApp::applyTheme(m_liteApp->resourcePath(), qss)) {
        m_liteApp->settings()->setValue(LITEAPP_QSS, qss);
    }

    for (int i = 0; i < m_keysModel->rowCount(); i++) {
        QStandardItem *root = m_keysModel->item(i,0);
        if (!root) {
            continue;
        }
        LiteApi::IActionContext *actionContext = m_liteApp->actionManager()->actionContextForName(root->text());
        if (!actionContext) {
            continue;
        }

        for (int j = 0; j < root->rowCount(); j++) {
            QStandardItem *id = root->child(j,0);
            if (!id) {
                continue;
            }
            QStandardItem *bind = root->child(j,2);
            if (!bind) {
                continue;
            }
            auto *info = actionContext->actionInfo(id->text());
            if (info && info->ks != bind->text())
                m_liteApp->actionManager()->setActionShourtcuts(id->text(), bind->text());
       }
    }
}

void LiteAppOption::load()
{
    QSettings global(m_liteApp->resourcePath()+"/liteapp/config/global.ini",QSettings::IniFormat);
    bool storeLocal = global.value(LITEIDE_STORELOCAL,false).toBool();
    const bool available = SettingsFile::portableAvailable();
    ui->storeLocalCheckBox->setEnabled(available);
    ui->storeLocalCheckBox->setChecked(storeLocal && available);

    QString locale = QLocale::system().name();
    locale = m_liteApp->settings()->value(LITEAPP_LANGUAGE,locale).toString();
    if (!locale.isEmpty()) {
        for (int i = 0; i < ui->langComboBox->count(); i++) {
            if (locale == ui->langComboBox->itemData(i).toString()) {
                ui->langComboBox->setCurrentIndex(i);
                break;
            }
        }
    }

    QString qss = m_liteApp->settings()->value(LITEAPP_QSS,"default.qss").toString();
    int index = ui->qssComboBox->findText(qss,Qt::MatchFixedString);
    ui->qssComboBox->setCurrentIndex(index >= 0 ? index : ui->qssComboBox->findText("default.qss"));

    int max = m_liteApp->settings()->value(LITEAPP_MAXRECENTFILES,32).toInt();
    //ui->maxRecentLineEdit->setText(QString("%1").arg(max));
    ui->maxRecentFilesSpinBox->setValue(max);
    max = m_liteApp->settings()->value(LITEAPP_MAXEDITORCOUNT,64).toInt();
    ui->maxEditorCountSpinBox->setValue(max);
    //ui->autoCloseProjecEditorsCheckBox->setChecked(b);
    bool b1 = m_liteApp->settings()->value(LITEAPP_AUTOLOADLASTSESSION,true).toBool();
    ui->autoLoadLastSessionCheckBox->setChecked(b1);
    bool b4 = m_liteApp->settings()->value(LITEAPP_EDITTABSCLOSABLE,true).toBool();
    ui->editorTabsClosableCheckBox->setChecked(b4);

//    bool b5 = m_liteApp->settings()->value(LITEAPP_STARTUPRELOADFOLDERS,true).toBool();
//    ui->startupReloadFoldersCheckBox->setChecked(b5);

    bool b6 = m_liteApp->settings()->value(LITEAPP_STARTUPRELOADFILES,true).toBool();
    ui->startupReloadFilesCheckBox->setChecked(b6);

    bool b7 = m_liteApp->settings()->value(LITEAPP_FILEWATCHERAUTORELOAD,false).toBool();
    ui->fileWatcherAutoReloadCheckBox->setChecked(b7);

    bool b8 = m_liteApp->settings()->value(LITEAPP_EDITTABSENABLEWHELL,true).toBool();
    ui->editorTabsEnableWhellCheckBox->setChecked(b8);

    int id = m_liteApp->settings()->value(LITEAPP_TOOLBARICONSIZE,0).toInt();
    if (id >= 0 && id < ui->buttonGroup->buttons().size()) {
        ui->buttonGroup->buttons().at(id)->setChecked(true);
    }


    bool toolwndshortcuts = m_liteApp->settings()->value(LITEAPP_TOOLWINDOW_SHORTCUTS,true).toBool();
    ui->toolWindowShortcutsCheckBox->setChecked(toolwndshortcuts);

    bool ext = m_liteApp->settings()->value(LITEAPP_EDITORMOUSEEXTNAVIGATE,true).toBool();
    ui->editorMouseExtNavigateCheckBox->setChecked(ext);

    ui->standardCheckBox->setChecked(true);
    autoLoadLastSessionToggled(ui->autoLoadLastSessionCheckBox->isChecked());

    this->reloadShortcuts();
}

void LiteAppOption::reloadShortcuts()
{
    m_keysModel->removeRows(0,m_keysModel->rowCount());
    foreach(QString name, m_liteApp->actionManager()->actionContextNameList() ) {
        LiteApi::IActionContext *actionContext = m_liteApp->actionManager()->actionContextForName(name);
        if (actionContext) {
            QStandardItem *root = new QStandardItem(name);
            root->setEditable(false);
            foreach(QString id, actionContext->actionKeys()) {
                LiteApi::ActionInfo *info = actionContext->actionInfo(id);
                if (!info) {
                    continue;
                }
                QStandardItem *item = new QStandardItem(id);
                item->setEditable(false);
                QStandardItem *label = new QStandardItem(info->label);
                label->setEditable(false);
                QStandardItem *std = new QStandardItem;
                std->setCheckable(true);
                std->setEnabled(false);
                std->setCheckState(info->standard?Qt::Checked:Qt::Unchecked);
                QStandardItem *bind = new QStandardItem(info->ks);
                bind->setEditable(true);
                bind->setData(info->defks);
                if (info->ks != info->defks) {
                    QFont font = bind->font();
                    font.setBold(true);
                    bind->setFont(font);
                }
                QStandardItem *native = new QStandardItem(ActionManager::formatShortcutsNativeString(info->ks));
                native->setEditable(false);

                root->appendRow(QList<QStandardItem*>() << item << label << bind << native << std);
            }
            m_keysModel->appendRow(root);
        }
    }
    ui->keysTreeView->expandAll();
    updateShortcutRows();
}

static bool disjointShortcuts(const QString &a, const QString &b)
{
    const auto pair = [&](const QString &left, const QString &right) {
        return (a == left && b == right) || (b == left && a == right);
    };
    return pair("StartDebug", "Continue") || pair("Gofmt", "FormatJson") ||
           pair("Gofmt", "AutoIndent") || pair("FormatJson", "AutoIndent");
}

void LiteAppOption::updateShortcutRows()
{
    const bool hideStandard = ui->standardCheckBox->isChecked();
    QHash<QKeySequence, QList<QStandardItem *>> owners;
    QStringList warnings;
    for (int i = 0; i < m_keysModel->rowCount(); ++i) {
        auto *root = m_keysModel->item(i);
        for (int row = 0; row < root->rowCount(); ++row) {
            auto *bind = root->child(row, 2);
            const bool standard = root->child(row, 4)->checkState() == Qt::Checked;
            ui->keysTreeView->setRowHidden(row, root->index(),
                hideStandard && standard && bind->text() == bind->data().toString());
            auto *id = root->child(row, 0);
            for (const auto &key : ActionManager::toShortcuts(bind->text())) {
                auto &bindings = owners[key];
                for (auto *other : std::as_const(bindings)) {
                    if (other == id || disjointShortcuts(id->text(), other->text())) continue;
                    const QString &group = root->text();
                    const QString &previous = other->parent()->text();
                    if ((group == "Document" && previous == "Editor") ||
                        (group == "Editor" && previous == "Document")) continue;
                    warnings.append(tr("%1 is assigned to both %2 and %3.")
                        .arg(key.toString(QKeySequence::NativeText),
                             other->parent()->child(other->row(), 1)->text(), root->child(row, 1)->text()));
                }
                bindings.append(id);
            }
        }
    }
    ui->shortcutWarning->setText(warnings.value(0));
    ui->shortcutWarning->setToolTip(warnings.join('\n'));
    ui->shortcutWarning->setVisible(!warnings.isEmpty());
}

void LiteAppOption::shortcutChanged(QStandardItem *bind)
{
    if (!bind || !bind->parent() || bind->column() != 2) return;
    const QSignalBlocker blocker(m_keysModel);
    bind->setText(ActionManager::formatShortcutsString(bind->text()));
    bind->parent()->child(bind->row(), 3)->setText(ActionManager::formatShortcutsNativeString(bind->text()));
    QFont font = bind->font();
    font.setBold(bind->text() != bind->data().toString());
    bind->setFont(font);
    updateShortcutRows();
}

void LiteAppOption::resetAllShortcuts()
{
    for (int i = 0; i < m_keysModel->rowCount(); ++i) {
        auto *root = m_keysModel->item(i);
        for (int row = 0; row < root->rowCount(); ++row) {
            auto *bind = root->child(row, 2);
            bind->setText(bind->data().toString());
        }
    }
}

void LiteAppOption::resetShortcuts()
{
    const auto index = ui->keysTreeView->currentIndex();
    if (!index.parent().isValid()) return;
    auto *bind = m_keysModel->itemFromIndex(index.siblingAtColumn(2));
    if (bind) bind->setText(bind->data().toString());
}

// Scheme files already distinguish the Document and Editor groups.
static QString schemeKey(const QString &group, const QString &id)
{
    // Keep existing keyboard schemes compatible after moving Go to Line to Quick Open.
    if (id == "GotoLine") return "Editor/GotoLine";
    if (group == "Document" && (id == "DocumentIncreaseFontSize" || id == "DocumentDecreaseFontSize"))
        return group + "/" + id.sliced(group.size());
    return group + "/" + id;
}

void LiteAppOption::importShortcuts()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QString filePath = QFileDialog::getOpenFileName(m_liteApp->mainWindow(),tr("Import Keyboard Mapping Scheme"),dir,QString(tr("Keyboard Mapping Scheme (%1)")).arg("*.kms"));
    if (filePath.isEmpty()) {
        return;
    }
    QSettings read(filePath,QSettings::IniFormat);
    int version = read.value("liteide/version", read.value("liteidex/version", 0)).toInt();
    if (version < 1) {
        QMessageBox::critical(m_liteApp->mainWindow(),"Import Error",QString(tr("Could not read scheme from %1!")).arg(filePath));
        return;
    }

    for (int i = 0; i < m_keysModel->rowCount(); i++) {
        QStandardItem *root = m_keysModel->item(i,0);
        for (int j = 0; j < root->rowCount(); j++) {
            QStandardItem *id = root->child(j,0);
            if (!id) {
                continue;
            }
            QStandardItem *bind = root->child(j,2);
            if (!bind) {
                continue;
            }
            const QVariant current = read.value(schemeKey(root->text(), id->text()));
            const QString legacyId = ActionManager::legacyGoShortcutId(id->text());
            const QString legacyGroup = id->text() == "OrganizeImports" ? "GoFmt/" : "Gopls/";
            const QVariant legacy = legacyId.isEmpty() ? QVariant() : read.value(legacyGroup + legacyId);
            if (legacy.isValid()) {
                const QString shortcuts = current.isValid() ? current.toString() : bind->text();
                bind->setText(ActionManager::mergeShortcuts(shortcuts, legacy.toString()));
            } else if (current.isValid()) {
                bind->setText(ActionManager::formatShortcutsString(current.toString()));
            }
        }
    }
}

void LiteAppOption::exportShortcuts()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QString filePath = QFileDialog::getSaveFileName(m_liteApp->mainWindow(),tr("Export Keyboard Mapping Scheme"),dir,QString(tr("Keyboard Mapping Scheme (%1)")).arg("*.kms"));
    if (filePath.isEmpty()) {
        return;
    }
    QFileInfo info(filePath);
    if (info.suffix() != "kms") {
        filePath += ".kms";
    }

    QSettings write(filePath,QSettings::IniFormat);
    if (!write.isWritable()) {
        QMessageBox::critical(m_liteApp->mainWindow(),"Export Error",QString(tr("Could not write scheme to %1!")).arg(filePath));
        return;
    }
    write.clear();
    write.setValue("liteide/version",1);
    for (int i = 0; i < m_keysModel->rowCount(); i++) {
        QStandardItem *root = m_keysModel->item(i,0);
        for (int j = 0; j < root->rowCount(); j++) {
            QStandardItem *id = root->child(j,0);
            if (!id) {
                continue;
            }
            QStandardItem *bind = root->child(j,2);
            if (!bind) {
                continue;
            }
            write.setValue(schemeKey(root->text(), id->text()), bind->text());
        }
    }
}

void LiteAppOption::autoLoadLastSessionToggled(bool b)
{
    //ui->startupReloadFoldersCheckBox->setEnabled(b);
    ui->startupReloadFilesCheckBox->setEnabled(b);
}
