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
// Module: optionsbrowser.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "optionsbrowser.h"
#include "ui_optionswidget.h"

#include <QAbstractItemModel>
#include <QComboBox>
#include <QFileInfo>
#include <QGroupBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QSpinBox>
#include <QTreeWidget>
#include <QHeaderView>
#include <QStyle>
#include <QTextEdit>
#include <QTreeView>

namespace {

QString editorColorForTheme(const QString &theme)
{
    const QString name = QFileInfo(theme).completeBaseName();
    if (name == QStringLiteral("default_macos") || name == QStringLiteral("coffee")) {
        return QStringLiteral("default.xml");
    }
    if (name == QStringLiteral("vs-dark") || name == QStringLiteral("vs-dark-hdpi") ||
        name == QStringLiteral("black")) {
        return QStringLiteral("dark.xml");
    }
    if (name == QStringLiteral("gray")) {
        return QStringLiteral("dark-gray.xml");
    }
    return name + QStringLiteral(".xml");
}

} // namespace

OptionsBrowser::OptionsBrowser(QWidget *parent)
    : QDialog(parent), ui(new Ui::OptionsWidget)
{
    ui->setupUi(this);
    connect(ui->navigation, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        if (!item) {
            return;
        }
        if (!item->parent()) {
            item->setExpanded(true);
            ui->navigation->setCurrentItem(m_lastChild.value(item, item->child(0)));
            return;
        }
        item->parent()->setExpanded(true);
        m_lastChild.insert(item->parent(), item);
        ui->stackedWidget->setCurrentIndex(item->data(0, Qt::UserRole).toInt());
        loadPage(ui->stackedWidget->currentWidget());
    });
    connect(ui->buttonBox, &QDialogButtonBox::clicked, this, &OptionsBrowser::buttonClicked);
}

OptionsBrowser::~OptionsBrowser()
{
    qDeleteAll(m_options);
    delete ui;
}

void OptionsBrowser::addOption(LiteApi::IOption *option)
{
    if (!option || !option->widget()) {
        delete option;
        return;
    }
    option->setParent(this);
    m_options.append(option);
    watchChanges(option);
}

void OptionsBrowser::addPage(Category category, const QString &title, const QString &id,
                             std::initializer_list<Section> sections)
{
    QList<LiteApi::IOption *> owners;
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    for (const auto &section : sections) {
        if (!section.widget) {
            continue;
        }
        layout->addWidget(section.widget);
        // Former tab pages stay explicitly hidden when moved out of their stack.
        section.widget->show();
        if (!owners.contains(section.owner)) {
            owners.append(section.owner);
        }
    }
    if (owners.isEmpty()) {
        delete content;
        return;
    }
    if (layout->count() > 1) {
        layout->addStretch();
    }
    auto *parent = m_categories.value(category);
    if (!parent) {
        const QStringList labels = {tr("General"), tr("Appearance"), tr("Editor"),
                                    tr("Environment Variables"), tr("Build and Run"), tr("Other")};
        parent = new QTreeWidgetItem({labels.at(category)});
        ui->navigation->addTopLevelItem(parent);
        m_categories.insert(category, parent);
    }
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    scroll->setProperty("optionPage", id);
    m_pageOptions.insert(scroll, owners);
    auto *item = new QTreeWidgetItem(parent, {title});
    item->setData(0, Qt::UserRole, ui->stackedWidget->addWidget(scroll));
    m_pages.insert(id, item);
    for (auto *owner : owners) {
        if (!m_pages.contains(owner->mimeType())) {
            m_pages.insert(owner->mimeType(), item);
        }
    }
}

void OptionsBrowser::createPages()
{
    QMap<QString, LiteApi::IOption *> options;
    for (auto *option : m_options) {
        options.insert(option->mimeType(), option);
    }
    auto *app = options.take("option/liteapp");
    auto *editor = options.take("option/liteeditor");
    auto *output = options.take("option/liteoutput");
    auto *terminal = options.take("option/terminal");
    const auto section = [](LiteApi::IOption *owner, const char *name, const QString &title = {}) {
        QWidget *widget = owner ? owner->widget()->findChild<QWidget *>(QLatin1String(name)) : nullptr;
        if (auto *box = qobject_cast<QGroupBox *>(widget); box && !title.isEmpty()) {
            box->setTitle(title);
        }
        return Section{owner, widget};
    };
    const auto whole = [&](const QString &id) {
        auto *owner = options.take(id);
        return Section{owner, owner ? owner->widget() : nullptr};
    };

    auto theme = section(app, "themeGroup");
    auto colors = section(editor, "colorSchemeGroup");
    auto follow = section(output, "useColorSchemeCheckBox");
    auto *themeChoice = theme.widget ? theme.widget->findChild<QComboBox *>("qssComboBox") : nullptr;
    auto *scheme = colors.widget ? colors.widget->findChild<QComboBox *>("styleComboBox") : nullptr;
    if (themeChoice && scheme) {
        connect(themeChoice, &QComboBox::activated, this, [themeChoice, scheme, follow](int index) {
            const int match = scheme->findText(editorColorForTheme(themeChoice->itemText(index)));
            if (match >= 0) {
                scheme->setCurrentIndex(match);
                if (auto *button = qobject_cast<QAbstractButton *>(follow.widget)) {
                    button->setChecked(true);
                }
            }
        });
    }

    addPage(General, tr("Startup and Session"), "option/liteapp", {
        section(app, "interfaceGroup"), section(app, "startupGroup"), section(app, "sessionGroup"),
        section(app, "recentFilesGroup"), section(app, "storageGroup"), section(output, "outputDisplayGroup", tr("Output"))});
    addPage(General, tr("Keyboard Shortcuts"), "general/keyboard", {section(app, "keyboardPage")});
    addPage(Appearance, tr("Theme and Layout"), "appearance/theme", {
        theme, colors, follow, section(app, "iconGroup"), section(app, "iconSizeGroup")});
    addPage(Appearance, tr("Fonts"), "appearance/editor", {
        section(editor, "editorFontGroup", tr("Editor")), section(output, "outputFontGroup", tr("Output")),
        section(terminal, "terminalFontGroup", tr("Terminal"))});
    m_pages.insert("appearance/layout", m_pages.value("appearance/theme"));

    addPage(Editing, tr("Editing and Saving"), "option/liteeditor", {
        section(editor, "behaviorGroup"), section(app, "autoSaveGroup"), section(app, "fileChangesGroup"),
        section(editor, "loadFileGroup"), whole("option/golangfmt")});
    addPage(Editing, tr("Display and Navigation"), "editor/navigation", {
        section(editor, "displayGroup"), section(app, "tabControlsGroup"), section(app, "tabLimitGroup"),
        section(app, "navigationGroup"), whole("option/quickopen"), whole("option/golangast")});
    addPage(Editing, tr("Code Assistance"), "editor/assistance", {
        section(editor, "completionGroup"), whole("option/gopls"), whole("option/golangedit")});
    addPage(Editing, tr("File Types"), "editor/filetypes", {section(editor, "fileTypesPage")});
    addPage(Environment, QStringLiteral("Go"), "option/liteenv", {whole("option/liteenv")});
    addPage(Environment, QStringLiteral("LiteIDE"), "option/ideenvironment", {whole("option/ideenvironment")});
    addPage(Build, tr("Build"), "option/litebuild", {whole("option/litebuild")});
    addPage(Build, tr("Debug"), "option/litedebug", {whole("option/litedebug"), whole("option/dlvdebugger")});
    for (auto *option : options) {
        addPage(Other, option->name(), option->mimeType(), {{option, option->widget()}});
    }

    ui->navigation->header()->setStretchLastSection(false);
    ui->navigation->expandAll();
    ui->navigation->resizeColumnToContents(0);
    ui->navigation->setFixedWidth(ui->navigation->columnWidth(0) +
                                  style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 8);
    ui->navigation->collapseAll();
}

int OptionsBrowser::execute(const QString &id)
{
    m_loaded.clear();
    m_changed.clear();
    if (m_categories.isEmpty()) {
        createPages();
    }
    auto *item = m_pages.value(id, ui->navigation->currentItem());
    if (!item && ui->navigation->topLevelItemCount()) {
        item = ui->navigation->topLevelItem(0)->child(0);
    }
    ui->navigation->setCurrentItem(item);
    loadPage(ui->stackedWidget->currentWidget());
    return exec();
}

QString OptionsBrowser::currentPage() const
{
    auto *page = ui->stackedWidget->currentWidget();
    return page ? page->property("optionPage").toString() : QString();
}

void OptionsBrowser::loadPage(QWidget *page)
{
    const QScopedValueRollback loading(m_loading, true);
    for (auto *option : m_pageOptions.value(page)) {
        if (!m_loaded.contains(option)) {
            option->load();
            m_loaded.insert(option);
        }
    }
}

void OptionsBrowser::watchChanges(LiteApi::IOption *option)
{
    const auto changed = [this, option] {
        if (!m_loading && m_loaded.contains(option)) {
            m_changed.insert(option);
        }
    };
    auto *widget = option->widget();
    for (auto *control : widget->findChildren<QAbstractButton *>()) {
        connect(control, &QAbstractButton::toggled, this, changed);
    }
    for (auto *control : widget->findChildren<QComboBox *>()) {
        connect(control, &QComboBox::currentIndexChanged, this, changed);
        connect(control, &QComboBox::editTextChanged, this, changed);
    }
    for (auto *control : widget->findChildren<QLineEdit *>()) {
        connect(control, &QLineEdit::textChanged, this, changed);
    }
    for (auto *control : widget->findChildren<QPlainTextEdit *>()) {
        connect(control, &QPlainTextEdit::textChanged, this, changed);
    }
    for (auto *control : widget->findChildren<QTextEdit *>()) {
        connect(control, &QTextEdit::textChanged, this, changed);
    }
    for (auto *control : widget->findChildren<QSpinBox *>()) {
        connect(control, &QSpinBox::valueChanged, this, changed);
    }
    for (auto *control : widget->findChildren<QDoubleSpinBox *>()) {
        connect(control, &QDoubleSpinBox::valueChanged, this, changed);
    }
    for (auto *view : widget->findChildren<QTreeView *>()) {
        if (view->model() && view->editTriggers() != QAbstractItemView::NoEditTriggers) {
            connect(view->model(), &QAbstractItemModel::dataChanged, this, changed);
            connect(view->model(), &QAbstractItemModel::rowsInserted, this, changed);
            connect(view->model(), &QAbstractItemModel::rowsRemoved, this, changed);
        }
    }
}

void OptionsBrowser::buttonClicked(QAbstractButton *button)
{
    switch (ui->buttonBox->buttonRole(button)) {
    case QDialogButtonBox::AcceptRole:
        applyChanges();
        accept();
        break;
    case QDialogButtonBox::ApplyRole:
        applyChanges();
        break;
    case QDialogButtonBox::RejectRole:
        reject();
        break;
    default:
        break;
    }
}

void OptionsBrowser::applyChanges()
{
    const QScopedValueRollback loading(m_loading, true);
    QStringList applied;
    for (auto *option : m_options) {
        if (m_changed.contains(option)) {
            option->save();
            applied.append(option->mimeType());
        }
    }
    m_changed.clear();
    for (const QString &mimeType : applied) {
        emit applyOption(mimeType);
    }
}
