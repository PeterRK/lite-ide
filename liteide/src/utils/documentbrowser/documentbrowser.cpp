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
// Module: documentbrowser.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "documentbrowser.h"
#include "extension/extension.h"

#include <QTextBrowser>
#include <QVBoxLayout>
#include <QScrollBar>
#include <QStatusBar>
#include <QComboBox>
#include <QToolBar>
#include <QAction>
#include <QFileInfo>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end


DocumentBrowser::DocumentBrowser(LiteApi::IApplication *app, QObject *parent) :
    LiteApi::IDocumentBrowser(parent),
    m_liteApp(app),
    m_extension(new Extension)
{
    m_widget = new QWidget;

    m_textBrowser = new QTextBrowser(m_widget);
    m_textBrowser->setOpenLinks(false);
    m_textBrowser->setOpenExternalLinks(false);

    m_toolBar = new QToolBar;
    m_toolBar->setIconSize(LiteApi::getToolBarIconSize(m_liteApp));

    m_backwardAct = new QAction(QIcon("icon:images/backward.png"),tr("Back"),this);
    m_forwardAct = new QAction(QIcon("icon:images/forward.png"),tr("Forward"),this);
    m_reloadUrlAct = new QAction(QIcon("icon:images/reload.png"),tr("Reload"),this);
    m_toolBar->addAction(m_backwardAct);
    m_toolBar->addAction(m_forwardAct);

    LiteApi::IActionContext *actionContext = m_liteApp->actionManager()->getActionContext(this,"Document");

    m_increaseFontSize = new QAction(tr("Increase Font Size"),this);
    actionContext->regAction(m_increaseFontSize,"DocumentIncreaseFontSize","Ctrl++;Ctrl+=");

    m_decreaseFontSize = new QAction(tr("Decrease Font Size"),this);
    actionContext->regAction(m_decreaseFontSize,"DocumentDecreaseFontSize","Ctrl+-");

    m_resetFontSize = new QAction(tr("Reset Font Size"),this);
    actionContext->regAction(m_resetFontSize,"ResizeFontSize","Ctrl+0");

    m_urlComboBox = new QComboBox;
    m_urlComboBox->setEditable(true);
    m_urlComboBox->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);

    m_toolBar->addSeparator();
    m_toolBar->addWidget(m_urlComboBox);
    m_toolBar->addAction(m_reloadUrlAct);

    QVBoxLayout *mainLayout = new QVBoxLayout;
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    mainLayout->addWidget(m_toolBar);
    mainLayout->addWidget(m_textBrowser);
    m_widget->setLayout(mainLayout);

    for (auto *action : {m_increaseFontSize, m_decreaseFontSize, m_resetFontSize}) {
        action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        m_widget->addAction(action);
    }

    connect(m_increaseFontSize,SIGNAL(triggered()),this,SLOT(increaseFontSize()));
    connect(m_decreaseFontSize,SIGNAL(triggered()),this,SLOT(decreaseFontSize()));
    connect(m_resetFontSize,SIGNAL(triggered()),this,SLOT(resetFontSize()));
    connect(m_textBrowser, &QTextBrowser::anchorClicked, this, &DocumentBrowser::linkClicked);
    connect(m_backwardAct,SIGNAL(triggered()),this,SLOT(backward()));
    connect(m_forwardAct,SIGNAL(triggered()),this,SLOT(forward()));
    connect(m_reloadUrlAct,SIGNAL(triggered()),this,SLOT(reloadUrl()));
    connect(m_urlComboBox,SIGNAL(textActivated(QString)),this,SLOT(activatedUrl(QString)));
    connect(this,SIGNAL(backwardAvailable(bool)),m_backwardAct,SLOT(setEnabled(bool)));
    connect(this,SIGNAL(forwardAvailable(bool)),m_forwardAct,SLOT(setEnabled(bool)));

    m_extension->addObject("LiteApi.IDocumentBrowser",this);
    m_extension->addObject("LiteApi.QTextBrowser",m_textBrowser);

    requestFontZoom(0);

    QPalette p = m_textBrowser->palette();
    p.setBrush(QPalette::Highlight,Qt::yellow);
    p.setColor(QPalette::HighlightedText,Qt::black);
    m_textBrowser->setPalette(p);

    emit backwardAvailable(false);
    emit forwardAvailable(false);
}

DocumentBrowser::~DocumentBrowser()
{
    if (m_widget) {
        delete m_widget;
    }
    if (m_extension) {
        delete m_extension;
    }
}

LiteApi::IExtension *DocumentBrowser::extension()
{
    return m_extension;
}

QWidget *DocumentBrowser::widget()
{
    return m_widget;
}

QString DocumentBrowser::name() const
{
    return m_name;
}

QString DocumentBrowser::mimeType() const
{
    return {};
}

void DocumentBrowser::onActive()
{
}


void DocumentBrowser::setName(const QString &t)
{
    m_name = t;
}

QComboBox *DocumentBrowser::urlComboBox()
{
    return m_urlComboBox;
}

void DocumentBrowser::scrollToAnchor(const QString &text)
{
    QUrl url = m_url;
    url.setFragment(text);
    setUrlHtml(url, {});
}

void DocumentBrowser::setUrlHtml(const QUrl &url,const QString &data)
{
    const QUrl previousUrl = m_url;
    if (!data.isEmpty()) {
        m_textBrowser->setHtml(data);
        const QString localFile = url.toLocalFile();
        if (!localFile.isEmpty()) {
            QStringList paths = m_textBrowser->searchPaths();
            paths.append(QFileInfo(localFile).path());
            paths.removeDuplicates();
            m_textBrowser->setSearchPaths(paths);
        }
    }
    m_url = url;
    if (!url.fragment().isEmpty()) {
        m_textBrowser->scrollToAnchor(url.fragment());
    } else {
        m_textBrowser->horizontalScrollBar()->setValue(0);
        m_textBrowser->verticalScrollBar()->setValue(0);
    }

    m_urlComboBox->blockSignals(true);
    int index = m_urlComboBox->findText(m_url.toString());
    if (index == -1) {
        m_urlComboBox->addItem(m_url.toString());
        index = m_urlComboBox->count()-1;
    }
    m_urlComboBox->setCurrentIndex(index);
    m_urlComboBox->blockSignals(false);

    if (!m_backwardStack.isEmpty() && url == m_backwardStack.top())
    {
        return;
    }

    if (!m_backwardStack.isEmpty()) {
        m_backwardStack.top() = previousUrl;
    }

    m_backwardStack.push(url);

    emit backwardAvailable(m_backwardStack.count() > 1);

    if (!m_forwardStack.isEmpty() && url == m_forwardStack.top()) {
        m_forwardStack.pop();
        emit forwardAvailable(m_forwardStack.count() > 0);
    } else {
        m_forwardStack.clear();
        emit forwardAvailable(false);
    }
}

void DocumentBrowser::activatedUrl(QString text)
{
    if (text.isEmpty()) {
        return;
    }
    QUrl url(text);
    requestUrl(url);
}

void DocumentBrowser::backward()
{
    if (m_backwardStack.count() <= 1) {
        return;
    }
    m_forwardStack.push(m_url);
    m_backwardStack.pop();
    emit requestUrl(m_backwardStack.top());
    emit backwardAvailable(m_backwardStack.count() > 1);
    emit forwardAvailable(true);
}

void DocumentBrowser::reloadUrl()
{
    emit requestUrl(m_url);
}

void DocumentBrowser::increaseFontSize()
{
    this->requestFontZoom(10);
}

void DocumentBrowser::decreaseFontSize()
{
    this->requestFontZoom(-10);
}

void DocumentBrowser::resetFontSize()
{
    int fontSize = m_liteApp->settings()->value(DOCUMENT_FONTSIZE,12).toInt();
    m_liteApp->settings()->setValue(DOCUMENT_FONTZOOM,100);
    QFont font = m_textBrowser->font();
    font.setPointSize(fontSize);
    m_textBrowser->setFont(font);
}

void DocumentBrowser::requestFontZoom(int zoom)
{
    int fontSize = m_liteApp->settings()->value(DOCUMENT_FONTSIZE,12).toInt();
    int fontZoom = m_liteApp->settings()->value(DOCUMENT_FONTZOOM,100).toInt();
    fontZoom += zoom;
    if (fontZoom <= 10) {
        return;
    }
    m_liteApp->settings()->setValue(DOCUMENT_FONTZOOM,fontZoom);
    QFont font = m_textBrowser->font();
    font.setPointSize(fontSize*fontZoom/100.0);
    m_textBrowser->setFont(font);
}

void DocumentBrowser::forward()
{
    if (m_forwardStack.isEmpty()) {
        return;
    }
    if (!m_backwardStack.isEmpty()) {
        m_backwardStack.top() = m_url;
    }
    m_backwardStack.push(m_forwardStack.pop());
    emit requestUrl(m_backwardStack.top());
    emit backwardAvailable(true);
    emit forwardAvailable(m_forwardStack.count() > 0);
}

void DocumentBrowser::linkClicked(QUrl url)
{
    if (url.path().isEmpty() && !url.fragment().isEmpty()) {
        m_liteApp->mainWindow()->statusBar()->clearMessage();
        this->scrollToAnchor(url.fragment());
        return;
    }
    emit requestUrl(url);
}
