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
// Module: golangfmt.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef GOLANGFMT_H
#define GOLANGFMT_H

#include <QObject>
#include <QList>
#include <QPointer>
#include <QTextCursor>
#include <QTimer>

#include "liteapi/liteapi.h"
#include "liteenvapi/liteenvapi.h"
#include "liteenvapi/gotoolchainquery.h"

class ProcessEx;

class GolangFmt : public QObject
{
    Q_OBJECT
public:
    explicit GolangFmt(LiteApi::IApplication *app,QObject *parent = 0);
public slots:
    void fmtStarted();
    void gofmt();
    void fmtOutput(QByteArray,bool);
    void fmtFinish(bool,int,QString);
    void editorAboutToSave(LiteApi::IEditor*);
    void applyOption(QString);
private:
    struct FormatRequest {
        QPointer<LiteApi::IEditor> editor;
        QString filePath;
        QString text;
        QProcessEnvironment environment;
        bool save;
        bool fixImports;
    };

    void applyFormat(LiteApi::IEditor *editor, bool success, const QByteArray &output,
                     const QByteArray &errors);
    void syncfmtEditor(LiteApi::IEditor *editor);
    void fmtEditor(LiteApi::IEditor *editor, bool save, bool fixImports);
    QString formatCommand(const QProcessEnvironment &env, const QString &fileName,
                          bool fixImports, QStringList &args) const;
    static bool isCurrentFormat(const FormatRequest &request);
    void startNextFormat();
    bool startFormatter(const FormatRequest &request);
    LiteApi::IApplication *m_liteApp;
    ProcessEx *m_process;
    QList<FormatRequest> m_formatQueue;
    FormatRequest m_activeFormat{};
    LiteApi::GoToolchainQuery m_toolchainQuery;
    QTimer m_formatTimeout;
    QByteArray m_data;
    QByteArray m_errData;
    bool m_fixImports;
    bool m_autofmt;
    bool m_syncfmt;
    int  m_timeout;
};

#endif // GOLANGFMT_H
