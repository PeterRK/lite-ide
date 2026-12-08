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
// Module: optionsbrowser.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef OPTIONSBROWSER_H
#define OPTIONSBROWSER_H

#include <QDialog>
#include <QSet>
#include <initializer_list>

#include "liteapi/liteapi.h"

namespace Ui {
class OptionsWidget;
}

class QAbstractButton;
class QTreeWidgetItem;

class OptionsBrowser : public QDialog
{
    Q_OBJECT
public:
    explicit OptionsBrowser(QWidget *parent = nullptr);
    ~OptionsBrowser() override;
    void addOption(LiteApi::IOption *option);
    int execute(const QString &mimeType);
    QString currentPage() const;

signals:
    void applyOption(QString);

private:
    enum Category { General, Appearance, Editing, Environment, Build, Assistant, Other };

    void createPages();
    struct Section {
        LiteApi::IOption *owner;
        QWidget *widget;
        bool advanced = false;
    };
    QWidget *addPage(Category category, const QString &title, const QString &id,
                     std::initializer_list<Section> sections);
    void loadPage(QWidget *page);
    void watchChanges(LiteApi::IOption *option);
    void buttonClicked(QAbstractButton *button);
    void applyChanges();

    Ui::OptionsWidget *ui;
    QList<LiteApi::IOption *> m_options;
    QMap<Category, QTreeWidgetItem *> m_categories;
    QMap<QString, QTreeWidgetItem *> m_pages;
    QMap<QTreeWidgetItem *, QTreeWidgetItem *> m_lastChild;
    QMap<QWidget *, QList<LiteApi::IOption *>> m_pageOptions;
    QSet<LiteApi::IOption *> m_loaded;
    QSet<LiteApi::IOption *> m_changed;
    bool m_loading = false;
};

#endif // OPTIONSBROWSER_H
