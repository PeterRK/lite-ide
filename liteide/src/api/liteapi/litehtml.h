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
// Module: litehtml.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef LITEHTML_H
#define LITEHTML_H

#include <QWidget>
#include <QUrl>
#include <QTextDocument>

namespace LiteApi {

class IHtmlWidget : public QObject
{
    Q_OBJECT
public:
    IHtmlWidget(QObject *parent) :QObject(parent){}
    virtual ~IHtmlWidget() {}
public:
    virtual QWidget *widget() const = 0;
    virtual void setSearchPaths(const QStringList &paths) = 0;
    virtual void setHtml(const QString &html, const QUrl &url) = 0;
    virtual QUrl url() const = 0;
    virtual void clear() = 0;
    virtual void scrollToAnchor(const QString &anchor) = 0;
    virtual void setScrollBarValue(Qt::Orientation orientation, int value) = 0;
    virtual int scrollBarValue(Qt::Orientation orientation) const = 0;
    virtual int scrollBarMinimum(Qt::Orientation orientation) const = 0;
    virtual int scrollBarMaximum(Qt::Orientation orientation) const = 0;
    virtual QString selectedText() const = 0;
    virtual bool findText(const QString & exp, QTextDocument::FindFlags options) = 0;
signals:
    void contentsSizeChanged();
    void loadFinished(bool);
    void anchorChanged(const QString & anchor);
    void linkClicked(const QUrl & url);
    void linkHovered(const QUrl & url);
};

} //namespace LiteApi

#endif // LITEHTML_H
