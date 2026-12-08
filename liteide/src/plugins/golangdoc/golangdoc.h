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
// Module: golangdoc.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef GOLANGDOC_H
#define GOLANGDOC_H

#include "golangdocapi/golangdocapi.h"

#include <QByteArray>
#include <QUrl>

class DocumentBrowser;
class ProcessEx;

class GolangDoc : public LiteApi::IGolangDoc
{
    Q_OBJECT
public:
    explicit GolangDoc(LiteApi::IApplication *app, QObject *parent = nullptr);
    ~GolangDoc() override;

    void openUrl(const QUrl &url, const QVariant &addin = QVariant()) override;
    void activeBrowser() override;

private:
    void readOutput(const QByteArray &data, bool error);
    void showDocumentation(bool error, int exitCode);

    LiteApi::IApplication *m_liteApp;
    DocumentBrowser *m_docBrowser;
    ProcessEx *m_process;
    QString m_goEditorDirectory;
    QUrl m_url;
    QByteArray m_output;
};

#endif // GOLANGDOC_H
