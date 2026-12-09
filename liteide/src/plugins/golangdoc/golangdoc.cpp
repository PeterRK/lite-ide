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
// Module: golangdoc.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "golangdoc.h"
#include "documentbrowser/documentbrowser.h"
#include "fileutil/fileutil.h"
#include "liteenvapi/liteenvapi.h"
#include "processex/processex.h"

#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QStringDecoder>

GolangDoc::GolangDoc(LiteApi::IApplication *app, QObject *parent)
    : LiteApi::IGolangDoc(parent),
      m_liteApp(app),
      m_docBrowser(new DocumentBrowser(app, this)),
      m_process(new ProcessEx(this))
{
    m_docBrowser->setName(tr("Go Package Documentation"));
    m_docBrowser->urlComboBox()->setEditable(false);
    app->editorManager()->registerBrowser(m_docBrowser);

    connect(m_docBrowser, &DocumentBrowser::requestUrl, this, [this](const QUrl &url) {
        openUrl(url);
    });
    connect(m_process, &ProcessEx::extOutput, this, &GolangDoc::readOutput);
    connect(m_process, &ProcessEx::extFinish, this, &GolangDoc::showDocumentation);
    connect(app->editorManager(), &LiteApi::IEditorManager::currentEditorChanged, this,
            [this](LiteApi::IEditor *editor) {
        if (editor && editor->mimeType() == QStringLiteral("text/x-gosrc") && !editor->filePath().isEmpty()) {
            m_goEditorDirectory = QFileInfo(editor->filePath()).absolutePath();
        }
    });
    app->extension()->addObject("LiteApi.IGolangDoc", this);
}

GolangDoc::~GolangDoc()
{
    delete m_docBrowser;
}

void GolangDoc::activeBrowser()
{
    m_liteApp->editorManager()->activeBrowser(m_docBrowser);
}

void GolangDoc::openUrl(const QUrl &url, const QVariant &)
{
    if (url.scheme() != QStringLiteral("pdoc") || url.path().isEmpty()) {
        return;
    }

    const QString path = url.path();
    const bool localPackage = QDir::isAbsolutePath(path) && QDir(path).exists();
    const QString directory = localPackage ? path : m_goEditorDirectory;
    const auto env = LiteApi::getGoEnvironmentForDirectory(m_liteApp, directory);
    const QString go = FileUtil::lookupGoSdkBin(QStringLiteral("go"), env);
    if (go.isEmpty()) {
        m_liteApp->appendLog("GolangDoc", "Cannot find go in the Go SDK or PATH", true);
        return;
    }

    m_process->stopAndWait(100, 2000);
    m_url = url;
    m_output.clear();
    m_process->setWorkingDirectory(directory.isEmpty() ? env.value(QStringLiteral("GOROOT")) : directory);
    m_process->setProcessEnvironment(env);
    m_process->start(go, {QStringLiteral("doc"), QStringLiteral("-all"),
                         localPackage ? QStringLiteral(".") : path});
}

void GolangDoc::readOutput(const QByteArray &data, bool error)
{
    if (error) {
        m_liteApp->appendLog("GolangDoc", QString::fromUtf8(data));
    } else {
        m_output.append(data);
    }
}

void GolangDoc::showDocumentation(bool error, int exitCode)
{
    if (error || exitCode != 0) {
        return;
    }
    QStringDecoder decoder(QStringConverter::encodingForData(m_output).value_or(QStringConverter::Utf8));
    const QString text = decoder(m_output);
    m_docBrowser->setUrlHtml(m_url, QStringLiteral("<pre>%1</pre>").arg(text.toHtmlEscaped()));
}
