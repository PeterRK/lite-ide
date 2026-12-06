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
// Module: golangsymbol.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "golangsymbol.h"
#include "golangasticon.h"
#include "golangast_global.h"
#include "fileutil/fileutil.h"
#include <liteenvapi/liteenvapi.h>
#include <QStandardItemModel>
#include <QSortFilterProxyModel>
#include <QProcess>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

namespace {

class GoSymbolItem : public QStandardItem
{
public:
    QString fileName;
    int line = 0;
    int column = 0;
};

QString tagInfo(const QString &tag)
{
    if (tag == "mm") {
        return "import";
    } else if (tag == "t") {
        return "type";
    } else if (tag == "s") {
        return "struct";
    } else if (tag == "i") {
        return "interface";
    } else if (tag == "v") {
        return "value";
    } else if (tag == "c") {
        return "const";
    } else if (tag == "f") {
        return "func";
    } else if (tag == "tm") {
        return "method";
    } else if (tag == "tf") {
        return "factory";
    } else if (tag == "tv") {
        return "field";
    }
    return QString();
}

void readLegacyPosition(GoSymbolItem *item, const QString &positions, const QStringList &files)
{
    for (const QString &position : positions.split(';')) {
        const auto fields = position.split(':');
        if (fields.size() != 3 && fields.size() != 5) {
            continue;
        }
        bool indexOk, lineOk, columnOk;
        const int index = fields[0].toInt(&indexOk);
        const int line = fields[1].toInt(&lineOk);
        const int column = fields[2].toInt(&columnOk);
        if (fields.size() == 5) {
            bool endLineOk, endColumnOk;
            fields[3].toInt(&endLineOk);
            fields[4].toInt(&endColumnOk);
            if (!endLineOk || !endColumnOk) {
                continue;
            }
        }
        if (indexOk && index >= 0 && index < files.size() && lineOk && columnOk) {
            item->fileName = files.at(index);
            item->line = line;
            item->column = column;
            return;
        }
    }
}

void appendLegacySymbols(QStandardItemModel *model, const QByteArray &data, const QString &separator,
                         bool showImports)
{
    QStringList files;
    QMap<int, QStandardItem *> previousLevelItems;
    QMap<QString, QStandardItem *> topLevelItems;
    bool mainPackage = false;
    for (QString line : QString::fromUtf8(data).split('\n')) {
        const int tipStart = line.indexOf('@');
        if (tipStart == 0) {
            files.append(line.mid(1));
            continue;
        }
        QString tip;
        if (tipStart > 0) {
            tip = line.mid(tipStart + 1);
            line.truncate(tipStart);
        }
        const auto fields = line.trimmed().split(separator);
        if (fields.size() < 3) {
            continue;
        }
        bool levelOk;
        const int level = fields[0].toInt(&levelOk);
        const QString &tag = fields[1];
        const QString &name = fields[2];
        if (!levelOk || tag.isEmpty() || name.isEmpty() || tag.startsWith('+')) {
            continue;
        }
        if (level == 0) {
            topLevelItems.clear();
        }
        if (tag == "p") {
            mainPackage = name == "main";
            continue;
        }
        if (!showImports && tag == "mm") {
            continue;
        }
        if (level == 1 && topLevelItems.contains(name)) {
            previousLevelItems[level] = topLevelItems.value(name);
            continue;
        }

        auto *item = new GoSymbolItem;
        item->setText(name);
        const bool exported = mainPackage || !(name.front().isLower() || name.front() == '_');
        item->setIcon(GolangAstIcon::instance()->iconFromTag(tag, exported));
        item->setToolTip(tip.isEmpty() ? tagInfo(tag) + ' ' + name : tip);
        if (tag == "b" && !tip.isEmpty()) {
            item->setText(tip);
            item->setToolTip(name);
        }
        if (fields.size() >= 4) {
            readLegacyPosition(item, fields[3], files);
        }
        if (tag == "tv") {
            if (const QStandardItem *parent = previousLevelItems.value(level - 1)) {
                item->setText(parent->text() + '.' + item->text());
            }
        }
        model->appendRow(item);
        previousLevelItems[level] = item;
        if (level == 1) {
            topLevelItems.insert(name, item);
        }
    }
}

LiteApi::ASTTAG_ENUM documentSymbolTag(int kind)
{
    // LSP SymbolKind values.
    switch (kind) {
    case 6: return LiteApi::TagTypeMethod;
    case 8: return LiteApi::TagTypeValue;
    case 11: return LiteApi::TagInterface;
    case 12: return LiteApi::TagFunc;
    case 13: return LiteApi::TagValue;
    case 14: return LiteApi::TagConst;
    case 23: return LiteApi::TagStruct;
    default: return LiteApi::TagType;
    }
}

void appendDocumentSymbols(QStandardItemModel *model, const QJsonArray &symbols, const QString &fileName,
                           const QString &prefix = {})
{
    for (const QJsonValue &value : symbols) {
        const QJsonObject symbol = value.toObject();
        const QString name = symbol.value("name").toString();
        if (name.isEmpty()) {
            continue;
        }
        const auto start = symbol.value("range").toObject().value("start").toObject();
        const auto selection = symbol.value("selectionRange").toObject().value("start").toObject();
        auto *item = new GoSymbolItem;
        item->setText(prefix + name);
        item->setToolTip(symbol.value("detail").toString());
        const auto tag = documentSymbolTag(symbol.value("kind").toInt());
        item->setIcon(GolangAstIcon::instance()->iconFromTagEnum(tag, name.front().isUpper()));
        item->fileName = fileName;
        item->line = selection.value("line").toInt(start.value("line").toInt()) + 1;
        item->column = selection.value("character").toInt(start.value("character").toInt()) + 1;
        model->appendRow(item);
        appendDocumentSymbols(model, symbol.value("children").toArray(), fileName, prefix + name + '.');
    }
}

} // namespace

GolangSymbol::GolangSymbol(LiteApi::IApplication *app, QObject *parent)
    : LiteApi::IQuickOpen(parent), m_liteApp(app)
{
    m_model = new QStandardItemModel(this);
    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(m_model);
    m_process = new QProcess(this);
    connect(m_process,SIGNAL(finished(int,QProcess::ExitStatus)),this,SLOT(finished(int,QProcess::ExitStatus)));
    m_matchCase = Qt::CaseInsensitive;
    m_importPath = true;
    m_astviewSep = ",,,";
    connect(app, &LiteApi::IApplication::loaded, this, [this] {
        m_documentSymbols = LiteApi::findExtensionObject<LiteApi::IGoDocumentSymbols*>(
            m_liteApp, "LiteApi.IGoDocumentSymbols");
        if (!m_documentSymbols) {
            return;
        }
        connect(m_documentSymbols, &LiteApi::IGoDocumentSymbols::documentSymbolsReady,
                this, &GolangSymbol::documentSymbolsReady);
        connect(m_documentSymbols, &LiteApi::IGoDocumentSymbols::documentSymbolsAvailabilityChanged,
                this, [this] {
            if (m_documentSymbolsRequest != 0 && !m_documentSymbols->documentSymbolsAvailable()) {
                m_documentSymbolsRequest = 0;
                requestLegacySymbols();
            }
        });
    });
}

QString GolangSymbol::id() const
{
    return "quickopen/golangsymbol";
}

QString GolangSymbol::info() const
{
    return tr("Quick Open Symbol by Name");
}

QString GolangSymbol::placeholderText() const
{
    return QString();
}

void GolangSymbol::activate()
{
   // m_liteApp->editorManager()->addNavigationHistory();
}

QAbstractItemModel *GolangSymbol::model() const
{
    return m_proxy;
}

QModelIndex GolangSymbol::rootIndex() const
{
    return QModelIndex();
}

void GolangSymbol::updateModel()
{
    cancel();
    m_matchCase = m_liteApp->settings()->value(GOLANGAST_QUICKOPEN_SYMBOL_MATCHCASE,false).toBool()?Qt::CaseSensitive:Qt::CaseInsensitive;
    m_importPath = m_liteApp->settings()->value(GOLANGAST_QUICKOPNE_SYMBOL_IMPORTPATH,true).toBool();

    m_model->clear();
    m_proxy->setFilterCaseSensitivity(m_matchCase);

    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (!editor || editor->mimeType() != "text/x-gosrc") {
        return;
    }
    m_filePath = editor->filePath();
    if (m_filePath.isEmpty()) {
        return;
    }
    // Use gotools when the user requests imports and the tool is available.
    if (m_documentSymbols && (!m_importPath || FileUtil::findExecute(LiteApi::getGotools(m_liteApp)).isEmpty())) {
        m_documentSymbolsRequest = m_documentSymbols->requestDocumentSymbols(editor);
        if (m_documentSymbolsRequest != 0) {
            return;
        }
    }
    requestLegacySymbols();
}

void GolangSymbol::requestLegacySymbols()
{
    const QString cmd = FileUtil::findExecute(LiteApi::getGotools(m_liteApp));
    if (m_filePath.isEmpty() || cmd.isEmpty() || m_process->state() != QProcess::NotRunning) {
        return;
    }
    const QFileInfo info(m_filePath);
    QStringList args;
    args << "astview";
    args << "-outline";
    args << "-sep" << m_astviewSep;
    args << "-tp";
    args << info.fileName();
    m_process->setWorkingDirectory(info.path());
    m_process->setEnvironment(LiteApi::getGoEnvironment(m_liteApp).toStringList());
    m_process->start(cmd,args);
}

QModelIndex GolangSymbol::filterChanged(const QString &text)
{
    m_proxy->setFilterFixedString(text);

    for (int i = 0; i < m_proxy->rowCount(); i++) {
        QModelIndex index = m_proxy->index(i,0);
        if (index.data().toString().startsWith(text,m_matchCase)) {
            gotoIndex(index,false);
            return index;
        }
    }
    return m_proxy->index(0,0);
}

bool GolangSymbol::gotoIndex(const QModelIndex &index,bool saveHistroy)
{
    QModelIndex i = m_proxy->mapToSource(index);
    if (!i.isValid()) {
        return false;
    }
    const auto *item = static_cast<const GoSymbolItem *>(m_model->itemFromIndex(i));
    if (item->fileName.isEmpty()) {
        return false;
    }
    QFileInfo info(QDir(QFileInfo(m_filePath).absolutePath()), item->fileName);
    LiteApi::gotoLine(m_liteApp, info.filePath(), item->line - 1, item->column - 1, true, saveHistroy);
    return true;
}

void GolangSymbol::indexChanged(const QModelIndex &index)
{
    gotoIndex(index,false);
}

bool GolangSymbol::selected(const QString &/*text*/, const QModelIndex &index)
{
    return gotoIndex(index,false);
}

void GolangSymbol::cancel()
{
    m_documentSymbolsRequest = 0;
    m_filePath.clear();
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(100);
    }
}

void GolangSymbol::documentSymbolsReady(int id, const QJsonArray &symbols, bool success)
{
    if (id != m_documentSymbolsRequest || m_filePath.isEmpty()) {
        return;
    }
    m_documentSymbolsRequest = 0;
    if (!success) {
        requestLegacySymbols();
        return;
    }
    appendDocumentSymbols(m_model, symbols, QFileInfo(m_filePath).fileName());
}

void GolangSymbol::finished(int code, QProcess::ExitStatus status)
{
    if (!m_filePath.isEmpty() && code == 0 && status == QProcess::NormalExit) {
        QByteArray ar = m_process->readAll();
        appendLegacySymbols(m_model, ar, m_astviewSep, m_importPath);
    }
}

GolangSymbolFactory::GolangSymbolFactory(LiteApi::IApplication *app, QObject *parent)
    : LiteApi::IQuickOpenAdapter(parent), m_liteApp(app)
{
    m_symbol = new GolangSymbol(app,this);
}

QStringList GolangSymbolFactory::mimeTypes() const
{
    return QStringList() << "text/x-gosrc";
}

LiteApi::IQuickOpen *GolangSymbolFactory::load(const QString &mimeType)
{
    if (mimeType == "text/x-gosrc") {
        return m_symbol;
    }
    return 0;
}
