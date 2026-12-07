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
// Module: liteeditorfile.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "liteeditorfile.h"
#include <QRegularExpression>
#include "liteeditor_global.h"
#include "editorutil/checkdata.h"
#include "fileutil/atomicfile.h"
#include <QFile>
#include <QTextDocument>
#include <QTextCodec>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTextStream>
#include <QMessageBox>
#include <QDir>
#include <QDebug>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

static bool decodeText(const QByteArray &data, QTextCodec *codec, QString &text)
{
    if (codec->name() == "UTF-8") {
        QStringDecoder decoder(QStringConverter::Utf8, QStringConverter::Flag::Stateless);
        text = decoder(data);
        return !decoder.hasError();
    }
    QTextCodec::ConverterState state;
    text = codec->toUnicode(data, data.size(), &state);
    return !state.invalidChars && !state.remainingChars;
}

LiteEditorFile::LiteEditorFile(LiteApi::IApplication *app, QObject *parent)
    : LiteApi::IFile(parent),
      m_liteApp(app)
{
    m_codec = QTextCodec::codecForName("utf-8");
    m_hasDecodingError = false;
    m_bReadOnly = false;
    m_bBinary = false;
    m_lineTerminatorMode = NativeLineTerminator;
}

QString LiteEditorFile::filePath() const
{
    return m_fileName;
}

bool LiteEditorFile::isReadOnly() const
{
    if (m_hasDecodingError) {
        return true;
    }
    return m_bReadOnly;
}

bool LiteEditorFile::isBinary() const
{
    return m_bBinary;
}

bool LiteEditorFile::saveText(const QString &fileName, const QString &text)
{
    QString saveText = text;
    if (m_lineTerminatorMode == CRLFLineTerminator) {
        saveText.replace(QLatin1Char('\n'), QLatin1String("\r\n"));
    }

    QByteArray data;
    if (m_bomEncoding) {
        QStringEncoder encoder(*m_bomEncoding, QStringConverter::Flag::WriteBom);
        data = encoder(saveText);
    } else if (m_codec->name() == "UTF-8") {
        data = saveText.toUtf8();
    } else {
        if (!m_codec->canEncode(saveText)) {
            m_liteApp->appendLog("LiteEditor", QString("Cannot save %1. Some characters cannot be encoded as %2.")
                                                    .arg(fileName, textCodec()), true);
            return false;
        }
        data = m_codec->fromUnicode(saveText);
    }

    const QString error = FileUtil::writeFileAtomically(fileName, data);
    if (!error.isEmpty()) {
        m_liteApp->appendLog("LiteEditor", QString("Cannot save %1: %2").arg(fileName, error), true);
        return false;
    }
    m_fileName = fileName;
    return true;
}

bool LiteEditorFile::reloadTextByCodec(const QString &codecName, QString &outText)
{
    setTextCodec(codecName);
    return loadFileHelper(m_fileName,m_mimeType,false,outText);
}

bool LiteEditorFile::reloadText(QString &outText)
{
    return loadText(m_fileName,m_mimeType,outText);
}

QString LiteEditorFile::mimeType() const
{
    return m_mimeType;
}

void LiteEditorFile::setTextCodec(const QString &name)
{
    QTextCodec *codec = QTextCodec::codecForName(name.toLatin1());
    if (codec) {
        m_codec = codec;
    }
}

QString LiteEditorFile::textCodec() const
{
    return m_codec->name();
}

bool LiteEditorFile::loadFileHelper(const QString &fileName, const QString &mimeType, bool bCheckCodec, QString &outText)
{
    QFile file(fileName);
    if (!file.open(QFile::ReadOnly)) {
        return false;
    }
    const QFileInfo fi(fileName);
    m_bReadOnly = !fi.isWritable();

    m_mimeType = mimeType;
    m_fileName = fileName;

    if (file.size() > (3 << 24)) {
        m_liteApp->appendLog("LiteEditor","Large file not open in the text editor! "+fileName,true);
        m_hasDecodingError = true;
        return false;
    }

    QByteArray buf = file.readAll();
    m_hasDecodingError = false;
    m_bBinary = false;

    m_bomEncoding.reset();
    const auto detected = QStringConverter::encodingForData(buf);
    const auto selected = QStringConverter::encodingForName(m_codec->name());
    const bool sameEncoding = detected && (selected == detected ||
        (selected == QStringConverter::Utf16 && (*detected == QStringConverter::Utf16BE || *detected == QStringConverter::Utf16LE)) ||
        (selected == QStringConverter::Utf32 && (*detected == QStringConverter::Utf32BE || *detected == QStringConverter::Utf32LE)));
    if (detected && (bCheckCodec || sameEncoding)) {
        m_bomEncoding = detected;
        if (auto *codec = QTextCodec::codecForName(QStringConverter::nameForEncoding(*detected))) {
            m_codec = codec;
        }
        QStringDecoder decoder(*detected, QStringConverter::Flag::Stateless);
        outText = decoder(buf);
        m_hasDecodingError = decoder.hasError();
    } else if (HasBinaryData(buf,32)) {
        m_liteApp->appendLog("LiteEditor","Open binary file in the text editor! "+fileName,true);
        m_bBinary = true;
        QByteArray testName = m_libucd.parse(buf);
        if (!testName.isEmpty()) {
            QTextCodec *c = QTextCodec::codecForName(testName);
            if (c && (c->mibEnum() != m_codec->mibEnum()) ) {
                m_codec = c;
            }
        }
        m_hasDecodingError = !decodeText(buf, m_codec, outText);
    } else {
        if (bCheckCodec) {
            m_codec = QTextCodec::codecForName("UTF-8");

            if (mimeType == "text/html" || mimeType == "text/xml") {
                m_codec = QTextCodec::codecForHtml(buf,QTextCodec::codecForName("utf-8"));
            } else {
                LiteApi::IMimeType *im = m_liteApp->mimeTypeManager()->findMimeType(mimeType);
                if (im) {
                    QString codecName = im->codec();
                    if (!codecName.isEmpty()) {
                        if (auto *codec = QTextCodec::codecForName(codecName.toLatin1())) {
                            m_codec = codec;
                        }
                    }
                }
            }
        }

        m_hasDecodingError = !decodeText(buf, m_codec, outText);

        if (m_hasDecodingError && bCheckCodec) {
            QByteArray testName = m_libucd.parse(buf);
            if (!testName.isEmpty()) {
                QTextCodec *c = QTextCodec::codecForName(testName);
                if (c && (c->mibEnum() != m_codec->mibEnum()) ) {
                    QString testText;
                    if (decodeText(buf, c, testText)) {
                        m_hasDecodingError = false;
                        m_codec = c;
                        outText = testText;
                    }
                }
            }
        }
    }

    int lf = outText.indexOf('\n');
    if (lf < 0) {
        m_lineTerminatorMode = NativeLineTerminator;
    } else if (lf == 0) {
        m_lineTerminatorMode = LFLineTerminator;
    } else {
        lf = outText.indexOf(QRegularExpression("[^\r]\n"), lf - 1);
        if (lf >= 0) {
            m_lineTerminatorMode = LFLineTerminator;
        } else {
            m_lineTerminatorMode = CRLFLineTerminator;
        }
    }

    if (m_lineTerminatorMode == CRLFLineTerminator) {
        outText.replace("\r\n","\n");
    }

    bool noprintCheck = m_liteApp->settings()->value(EDITOR_NOPRINTCHECK,true).toBool();
    if (noprintCheck && !LiteApi::mimeIsText(mimeType)) {
        for (int i = 0; i < outText.length(); i++) {
//            if (!outText[i].isPrint() && !outText[i].isSpace() && outText[i] != '\r' && outText[i] != '\n') {
//                outText[i] = '.';
//                m_hasDecodingError = true;
//            }
            if (IsBinaryCode(outText[i].unicode())) {
                outText[i] = '.';
                m_hasDecodingError = true;
            }
        }
    }

    if (m_hasDecodingError) {
        m_liteApp->appendLog("LiteEditor",QString("Decode file error! file:\"%1\" codec:%2").arg(fileName).arg(textCodec()),true);
    }

    return true;
}

bool LiteEditorFile::setLineEndUnix(bool b)
{
    if (this->isLineEndUnix() == b) {
        return false;
    }
    if (b) {
        m_lineTerminatorMode = LFLineTerminator;
    } else {
        m_lineTerminatorMode = CRLFLineTerminator;
    }
    return true;
}

bool LiteEditorFile::hasDecodingError() const
{
    return m_hasDecodingError;
}

bool LiteEditorFile::isLineEndUnix() const
{
    return m_lineTerminatorMode == LFLineTerminator;
}

bool LiteEditorFile::isLineEndWindow() const
{
    return m_lineTerminatorMode == CRLFLineTerminator;
}

void LiteEditorFile::setMimeType(const QString &mimeType)
{
    m_mimeType = mimeType;
}

bool LiteEditorFile::loadText(const QString &fileName, const QString &mimeType, QString &outText)
{    
    return loadFileHelper(fileName,mimeType,true,outText);
}
