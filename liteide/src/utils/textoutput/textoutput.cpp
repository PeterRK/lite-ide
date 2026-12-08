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
// Module: textoutput.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "textoutput.h"
#include "colorstyle/colorstyle.h"
#include "../liteapp/liteapp_global.h"
#include <QTextCharFormat>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QTextCursor>
#include <QTextBlock>
#include <QElapsedTimer>
#include <QTime>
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

enum OutputFormatProperty {
    OutputColorRole = QTextFormat::UserProperty,
    OutputDimmed
};

enum OutputColor {
    OutputText = 1,
    OutputTag,
    OutputError
};

} // namespace

TextOutput::TextOutput(LiteApi::IApplication *app, bool readOnly, QWidget *parent) :
    TerminalEdit(parent),
    m_liteApp(app)
{
    this->setReadOnly(readOnly);

    m_fmt = this->currentCharFormat();
    m_defPalette = this->palette();
    m_clrText = m_defPalette.color(QPalette::WindowText);
    m_clrTag = Qt::darkBlue;
    m_clrError = Qt::red;
    m_existsTimer.start();

    connect(m_liteApp->editorManager(),SIGNAL(colorStyleSchemeChanged()),this,SLOT(loadColorStyleScheme()));
    connect(m_liteApp->optionManager(),SIGNAL(applyOption(QString)),this,SLOT(applyOption(QString)));

    this->applyOption(OPTION_LITEOUTPUT);
}

void TextOutput::append(const QString &text)
{
    QTextCharFormat format = m_fmt;
    format.setProperty(OutputColorRole, OutputText);
    format.setForeground(m_clrText);
    appendAndReset(text, format);
}

void TextOutput::append(const QString &text,const QBrush &foreground)
{
    QTextCharFormat f = m_fmt;
    f.setForeground(foreground);
    appendAndReset(text, f);
}

void TextOutput::appendTag(const QString &text, bool error, bool time)
{
    QTextCharFormat f = m_fmt;
    f.setFontWeight(QFont::Bold);
    f.setProperty(OutputColorRole, error ? OutputError : OutputTag);
    f.setForeground(error ? m_clrError : m_clrTag);
    if (time) {
        appendAndReset(QTime::currentTime().toString("hh:mm:ss: ")+text, f);
    } else {
        appendAndReset(text, f);
    }
}

void TextOutput::appendAndReset(const QString &text, QTextCharFormat& f)
{
    TerminalEdit::append(text, &f);
    m_existsTimer.restart();
}

void TextOutput::updateExistsTextColor(bool force)
{
    if (force || m_existsTimer.hasExpired(2500)) {
        updateTextColors(true);
    }
}

void TextOutput::updateTextColors(bool dim)
{
    struct FormatChange {
        int position;
        int length;
        QTextCharFormat format;
    };
    QList<FormatChange> changes;
    for (QTextBlock block = document()->begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            QTextCharFormat format = fragment.charFormat();
            const QBrush oldForeground = format.foreground();
            QColor foreground;
            if (dim) {
                if (oldForeground.style() != Qt::SolidPattern || oldForeground.color().alpha() <= 160) {
                    continue;
                }
                foreground = oldForeground.color();
                format.setProperty(OutputDimmed, true);
            } else {
                switch (format.intProperty(OutputColorRole)) {
                case OutputText:
                    foreground = m_clrText;
                    break;
                case OutputTag:
                    foreground = m_clrTag;
                    break;
                case OutputError:
                    foreground = m_clrError;
                    break;
                default:
                    continue;
                }
            }

            if (format.boolProperty(OutputDimmed)) {
                foreground.setAlpha(qMin(foreground.alpha(), 160));
            }
            if (oldForeground != QBrush(foreground)) {
                format.setForeground(foreground);
                changes.append({fragment.position(), fragment.length(), format});
            }
        }
    }

    if (changes.isEmpty()) {
        return;
    }

    // Formatting changes can split text fragments, so apply them after traversal.
    QTextCursor cursor(document());
    cursor.beginEditBlock();
    for (const auto &change : changes) {
        cursor.setPosition(change.position);
        cursor.setPosition(change.position + change.length, QTextCursor::KeepAnchor);
        cursor.setCharFormat(change.format);
    }
    cursor.endEditBlock();
}

void TextOutput::setMaxLine(int max)
{
    this->setMaximumBlockCount(max);;
}

void TextOutput::setLineWrap(bool b)
{
    this->setLineWrapMode(b ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
}

bool TextOutput::isLineWrap() const
{
    return this->lineWrapMode() != QPlainTextEdit::NoWrap;
}

void TextOutput::loadColorStyleScheme()
{
    bool useColorShceme = m_liteApp->settings()->value(OUTPUT_USECOLORSCHEME,true).toBool();

    const ColorStyleScheme *colorScheme = m_liteApp->editorManager()->colorStyleScheme();
    const ColorStyle *text = colorScheme->findStyle("Text");
    const ColorStyle *selection = colorScheme->findStyle("Selection");
    const ColorStyle *keyword = colorScheme->findStyle("Keyword");
    const ColorStyle *error = colorScheme->findStyle("Error");

    QPalette p = this->m_defPalette;
    if (useColorShceme && text) {
        if (text->foregound().isValid()) {
            p.setColor(QPalette::Text,text->foregound());
            p.setColor(QPalette::WindowText, text->foregound());
        }
        if (text->background().isValid()) {
            p.setColor(QPalette::Base, text->background());
        }
    }
    if (useColorShceme && selection) {
        if (selection->foregound().isValid()) {
            p.setColor(QPalette::HighlightedText, selection->foregound());
        }
        if (selection->background().isValid()) {
            p.setColor(QPalette::Highlight, selection->background());
        }
        p.setBrush(QPalette::Inactive, QPalette::Highlight, p.highlight());
        p.setBrush(QPalette::Inactive, QPalette::HighlightedText, p.highlightedText());
    }

    QString sheet = QString("QPlainTextEdit{color:%1;background-color:%2;selection-color:%3;selection-background-color:%4;}")
                .arg(p.text().color().name())
                .arg(p.base().color().name())
                .arg(p.highlightedText().color().name())
                .arg(p.highlight().color().name());
    this->setPalette(p);
    this->setStyleSheet(sheet);

    const QColor previousText = m_clrText;
    const QColor previousTag = m_clrTag;
    const QColor previousError = m_clrError;
    m_clrText = p.text().color();

    if (useColorShceme && keyword && keyword->foregound().isValid()) {
        m_clrTag = keyword->foregound();
    } else {
        m_clrTag = Qt::darkBlue;
    }
    if (useColorShceme && error && error->foregound().isValid()) {
        m_clrError = error->foregound();
    } else {
        m_clrError = Qt::red;
    }

    if (m_clrText != previousText || m_clrTag != previousTag || m_clrError != previousError) {
        updateTextColors(false);
    }
}

void TextOutput::applyOption(QString opt)
{
    if (opt != OPTION_LITEOUTPUT) {
        return;
    }
    QString fontFamily = m_liteApp->settings()->value(OUTPUT_FAMILY).toString();
    int fontSize = m_liteApp->settings()->value(OUTPUT_FONTSIZE,12).toInt();

    int fontZoom = m_liteApp->settings()->value(OUTPUT_FONTZOOM,100).toInt();

    bool antialias = m_liteApp->settings()->value(OUTPUT_ANTIALIAS,true).toBool();

    int maxLines = m_liteApp->settings()->value(OUTPUT_MAXLINES,5000).toInt();

    QFont font = this->font();
    if (!fontFamily.isEmpty()) {
        font.setFamily(fontFamily);
    }

    font.setPointSize(fontSize*fontZoom/100.0);
    if (antialias) {
        font.setStyleStrategy(QFont::PreferAntialias);
    } else {
        font.setStyleStrategy(QFont::NoAntialias);
    }
    this->setFont(font);

    this->setMaxLine(maxLines);

    this->loadColorStyleScheme();
}
