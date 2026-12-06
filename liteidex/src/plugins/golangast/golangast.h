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
// Module: golangast.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef GOLANGAST_H
#define GOLANGAST_H

#include "liteapi/liteapi.h"
#include "golangastapi/golangastapi.h"
#include "symboltreeview/symboltreeview.h"
#include <QProcess>
#include <QStandardItemModel>
#include <QSortFilterProxyModel>

class QStackedWidget;
class AstWidget;
class QLabel;

class GolangAst : public LiteApi::IGolangAst
{
    Q_OBJECT
public:
    explicit GolangAst(LiteApi::IApplication *app, QObject *parent = 0);
    ~GolangAst();
    virtual QIcon iconFromTag(const QString &tag, bool pub) const;
    virtual QIcon iconFromTagEnum(LiteApi::ASTTAG_ENUM tag, bool pub) const;
public slots:
    void astFileEnable(bool);
    void editorAboutToClose(LiteApi::IEditor *editor);
    void editorChanged(LiteApi::IEditor*);
    void editorSaved(LiteApi::IEditor*);
    void finishedProcessFile(int,QProcess::ExitStatus);
    void updateAstNowFile();
    void syncOutline(bool b);
    void editorPositionChanged();
private:
    void requestLegacyOutline();
    void documentSymbolsReady(int id, const QJsonArray &symbols, bool success);
    LiteApi::IGoDocumentSymbols *m_documentSymbols = nullptr;
    int m_documentSymbolsRequest = 0;
    LiteApi::IApplication *m_liteApp;
    QTimer  *m_timerFile;
    QProcess *m_processFile;
    QString m_requestedFile;
    QStackedWidget *m_stackedWidget;
    QLabel    *m_blankWidget;
    LiteApi::IEditor *m_currentEditor;
    QPlainTextEdit   *m_currentPlainTextEditor;
    QMap<LiteApi::IEditor*,AstWidget*> m_editorAstWidgetMap;
    QAction *m_syncOutlineAct;
    bool    m_isSyncOutline;
    QByteArray m_astviewSep;
    QAction *m_outlineToolAct;
};

#endif // GOLANGAST_H
