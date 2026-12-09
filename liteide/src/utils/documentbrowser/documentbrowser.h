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
// Module: documentbrowser.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef DOCUMENTBROWSER_H
#define DOCUMENTBROWSER_H

#include "liteapi/liteapi.h"
#include "docbrowserapi/docbrowserapi.h"
#include <QStack>
#include <QUrl>
#include <QComboBox>

#define DOCUMENT_FONTSIZE "Documents/FontSize"
#define DOCUMENT_FONTZOOM "Documents/FontZoom"

class QTextBrowser;
class Extension;

class DocumentBrowser : public LiteApi::IDocumentBrowser
{
    Q_OBJECT
public:
    explicit DocumentBrowser(LiteApi::IApplication *app, QObject *parent);
    ~DocumentBrowser();
public:
    virtual LiteApi::IExtension *extension();
    virtual QWidget *widget();
    virtual QString name() const;
    virtual QString mimeType() const;
    virtual void onActive();
    void setName(const QString &t);
public:
    virtual void setUrlHtml(const QUrl &url,const QString &html);
    virtual void scrollToAnchor(const QString &text);
    virtual QComboBox *urlComboBox();
public slots:
    virtual void backward();
    virtual void forward();
    virtual void reloadUrl();
public slots:
    void increaseFontSize();
    void decreaseFontSize();
    void resetFontSize();
    void requestFontZoom(int zoom);
    void linkClicked(QUrl);
    void activatedUrl(QString text);
protected:
    LiteApi::IApplication   *m_liteApp;
    Extension     *m_extension;
    QWidget *m_widget;
    QTextBrowser *m_textBrowser;
    QToolBar     *m_toolBar;
    QAction      *m_backwardAct;
    QAction      *m_forwardAct;
    QAction      *m_reloadUrlAct;
    QAction      *m_increaseFontSize;
    QAction      *m_decreaseFontSize;
    QAction      *m_resetFontSize;
    QComboBox    *m_urlComboBox;
    QString     m_name;
    QUrl        m_url;
    QStack<QUrl> m_backwardStack;
    QStack<QUrl> m_forwardStack;
};

#endif // DOCUMENTBROWSER_H
