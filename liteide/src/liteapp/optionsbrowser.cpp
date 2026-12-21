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
#include "environment/liteenvoption.h"
#include "ui_optionswidget.h"

#include <QAbstractItemModel>
#include <QComboBox>
#include <QCommandLinkButton>
#include <QFileInfo>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolButton>
#include <QTreeWidget>
#include <QHeaderView>
#include <QStyle>
#include <QTextEdit>
#include <QTableView>
#include <QTreeView>

namespace {

QString editorColorForTheme(const QString &theme)
{
    const QString name = QFileInfo(theme).completeBaseName();
    if (name == QStringLiteral("default_macos") || name == QStringLiteral("coffee")) {
        return QStringLiteral("default.xml");
    }
    if (name == QStringLiteral("vs-dark") || name == QStringLiteral("black")) {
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
        if (item->childCount()) {
            item->setExpanded(true);
        } else if (item->parent()) {
            item->parent()->setExpanded(true);
        }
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

QWidget *OptionsBrowser::addPage(Category category, const QString &title, const QString &id,
                                 std::initializer_list<Section> sections)
{
    QList<LiteApi::IOption *> owners;
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    const bool combined = sections.size() > 1;
    if (!combined) {
        layout->setContentsMargins(0, 0, 0, 0);
    }
    QToolButton *advanced = nullptr;
    for (const auto &section : sections) {
        if (!section.widget) {
            continue;
        }
        if (combined && section.widget == section.owner->widget() && section.widget->layout() &&
            !qobject_cast<QGroupBox *>(section.widget)) {
            section.widget->layout()->setContentsMargins(0, 0, 0, 0);
        }
        if (section.advanced && !advanced) {
            advanced = new QToolButton(content);
            advanced->setText(tr("Advanced settings"));
            advanced->setCheckable(true);
            advanced->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            advanced->setArrowType(Qt::RightArrow);
            layout->addWidget(advanced, 0, Qt::AlignLeading);
            connect(advanced, &QToolButton::toggled, advanced, [advanced](bool open) {
                advanced->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
            });
        }
        layout->addWidget(section.widget);
        section.widget->setVisible(!section.advanced);
        if (section.advanced) {
            connect(advanced, &QToolButton::toggled, section.widget, &QWidget::setVisible);
        }
        if (!owners.contains(section.owner)) {
            owners.append(section.owner);
        }
    }
    if (owners.isEmpty()) {
        delete content;
        return nullptr;
    }
    if (combined) {
        layout->addStretch();
    }
    auto *parent = m_categories.value(category);
    if (!parent) {
        const QStringList labels = {tr("General"), tr("Appearance"), tr("Editor"),
                                    tr("Environment Variables"), tr("Build and Run"), tr("AI Assistant"), tr("Other")};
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
    auto *item = title.isEmpty() ? parent : new QTreeWidgetItem(parent, {title});
    item->setData(0, Qt::UserRole, ui->stackedWidget->addWidget(scroll));
    m_pages.insert(id, item);
    for (auto *owner : owners) {
        if (!m_pages.contains(owner->mimeType())) {
            m_pages.insert(owner->mimeType(), item);
        }
    }
    return content;
}

void OptionsBrowser::createPages()
{
    QMap<QString, LiteApi::IOption *> options;
    for (auto *option : m_options) {
        options.insert(option->mimeType(), option);
    }
    auto *app = options.take("option/liteapp");
    auto *editor = options.take("option/liteeditor");
    auto *format = options.take("option/golangfmt");
    auto *build = options.take("option/litebuild");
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

    const auto advanced = [](Section section) {
        section.advanced = true;
        return section;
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
        advanced(section(app, "recentFilesGroup")), advanced(section(app, "storageGroup"))});
    addPage(General, tr("Keyboard Shortcuts"), "general/keyboard", {section(app, "keyboardPage")});
    addPage(Appearance, tr("Theme and Layout"), "appearance/theme", {
        theme, colors, follow, section(app, "iconSizeGroup")});
    auto *fonts = addPage(Appearance, tr("Fonts"), "appearance/editor", {
        section(editor, "editorFontGroup", tr("Editor")), section(output, "outputFontGroup", tr("Output")),
        section(terminal, "terminalFontGroup", tr("Terminal")), whole("appearance/assistantfont")});
    if (fonts) {
        const auto metrics = fonts->fontMetrics();
        const int familyWidth = metrics.horizontalAdvance(QStringLiteral("DejaVu Sans Mono")) + 5 * metrics.height();
        const int sizeWidth = metrics.horizontalAdvance(QStringLiteral("000")) + 3 * metrics.height();
        for (auto *field : fonts->findChildren<QComboBox *>()) {
            field->setFixedWidth(field->objectName() == "sizeComboBox" ? sizeWidth : familyWidth);
        }
        if (auto *size = fonts->findChild<QSpinBox *>("assistantFontSize")) {
            size->setFixedWidth(sizeWidth);
        }
    }
    m_pages.insert("appearance/layout", m_pages.value("appearance/theme"));

    addPage(Editing, tr("Editing and Saving"), "option/liteeditor", {
        section(format, "formatGroup"), section(editor, "behaviorGroup"),
        section(app, "fileChangesGroup"), whole("option/golangedit"), advanced(section(editor, "loadFileGroup")),
        advanced(section(format, "syncGroup"))});
    addPage(Editing, tr("Display and Navigation"), "editor/navigation", {
        section(editor, "displayGroup"), section(app, "tabControlsGroup"), section(app, "tabLimitGroup"),
        section(app, "navigationGroup"), advanced(whole("option/quickopen")), advanced(whole("option/golangast"))});
    addPage(Editing, tr("Code Assistance"), "editor/assistance", {
        whole("option/gopls"), advanced(section(editor, "completionGroup"))});
    addPage(Editing, tr("File Types"), "editor/filetypes", {section(editor, "fileTypesPage")});
    addPage(Environment, QStringLiteral("Go"), "option/liteenv", {whole("option/liteenv")});
    addPage(Environment, QStringLiteral("LiteIDE"), "option/ideenvironment", {whole("option/ideenvironment")});
    const auto config = whole("option/buildconfig");
    if (config.owner)
        addPage(Build, config.owner->name(), config.owner->mimeType(), {config});
    addPage(Build, tr("Output Display"), "option/litebuild", {
        section(build, "buildOutputGroup"), section(output, "outputDisplayGroup", tr("Output")),
        advanced(section(build, "commandFilesGroup"))});
    const auto delve = whole("option/dlvdebugger");
    addPage(Build, tr("Debugger"), "option/litedebug", {
        section(delve.owner, "delveExecutableSection"), whole("option/litedebug"), advanced(delve)});
    addPage(Assistant, {}, "option/assistant", {whole("option/assistant")});
    for (auto *option : options) {
        addPage(Other, option->name(), option->mimeType(), {{option, option->widget()}});
    }

    for (auto *category : m_categories) {
        if (!category->childCount()) continue;
        auto *overview = new QWidget;
        auto *layout = new QVBoxLayout(overview);
        auto *heading = new QLabel(category->text(0));
        auto font = heading->font();
        font.setBold(true);
        heading->setFont(font);
        layout->addWidget(heading);
        for (int i = 0; i < category->childCount(); ++i) {
            auto *child = category->child(i);
            auto *link = new QCommandLinkButton(child->text(0));
            link->setIcon(QIcon());
            link->setAutoDefault(false);
            connect(link, &QCommandLinkButton::clicked, this, [this, child] {
                ui->navigation->setCurrentItem(child);
                ui->navigation->setFocus();
            });
            layout->addWidget(link, 0, Qt::AlignLeading);
        }
        layout->addStretch();
        category->setData(0, Qt::UserRole, ui->stackedWidget->addWidget(overview));
    }

    ui->navigation->header()->setStretchLastSection(false);
    ui->navigation->expandAll();
    ui->navigation->setIndentation(fontMetrics().height());
    ui->navigation->resizeColumnToContents(0);
    ui->navigation->setFixedWidth(ui->navigation->columnWidth(0) + 4);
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
    if (auto *environment = qobject_cast<LiteEnvOption *>(option)) {
        connect(environment, &LiteEnvOption::variablesChanged, this, changed);
        return;
    }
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
    for (auto *view : widget->findChildren<QAbstractItemView *>()) {
        if (!qobject_cast<QTreeView *>(view) && !qobject_cast<QTableView *>(view)) continue;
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
