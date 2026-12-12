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
// Module: jsonedit.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "jsonedit.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QAction>
#include <QMenu>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

// Qt supplies these strings at runtime via QJsonParseError::errorString().
// Keep the translations in our catalogs when lupdate removes obsolete entries.
[[maybe_unused]] static constexpr const char *jsonErrors[] = {
    QT_TRANSLATE_NOOP("QJsonParseError", "no error occurred"),
    QT_TRANSLATE_NOOP("QJsonParseError", "unterminated object"),
    QT_TRANSLATE_NOOP("QJsonParseError", "missing name separator"),
    QT_TRANSLATE_NOOP("QJsonParseError", "unterminated array"),
    QT_TRANSLATE_NOOP("QJsonParseError", "missing value separator"),
    QT_TRANSLATE_NOOP("QJsonParseError", "illegal value"),
    QT_TRANSLATE_NOOP("QJsonParseError", "invalid termination by number"),
    QT_TRANSLATE_NOOP("QJsonParseError", "illegal number"),
    QT_TRANSLATE_NOOP("QJsonParseError", "invalid escape sequence"),
    QT_TRANSLATE_NOOP("QJsonParseError", "invalid UTF8 string"),
    QT_TRANSLATE_NOOP("QJsonParseError", "unterminated string"),
    QT_TRANSLATE_NOOP("QJsonParseError", "object is missing after a comma"),
    QT_TRANSLATE_NOOP("QJsonParseError", "too deeply nested document"),
    QT_TRANSLATE_NOOP("QJsonParseError", "too large document"),
    QT_TRANSLATE_NOOP("QJsonParseError", "garbage at the end of the document"),
};

JsonEdit::JsonEdit(LiteApi::IApplication *app, QObject *parent)
    : QObject(parent), m_liteApp(app)
{
    LiteApi::IActionContext *actionContext = m_liteApp->actionManager()->getActionContext(this,"JsonEdit");

    m_verifyAct = new QAction(tr("Verify"),this);
    actionContext->regAction(m_verifyAct,"VerifyJson","");
    m_formatAct = new QAction(tr("Format Json"),this);
    actionContext->regAction(m_formatAct,"FormatJson","Ctrl+I");
    m_compactAct = new QAction(tr("Compact Json"),this);
    actionContext->regAction(m_compactAct,"CompactJson","");

    m_verifyAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    m_compactAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(m_liteApp->editorManager(),SIGNAL(editorCreated(LiteApi::IEditor*)),this,SLOT(editorCreated(LiteApi::IEditor*)));
    connect(m_liteApp->editorManager(),SIGNAL(editorSaved(LiteApi::IEditor*)),this,SLOT(editorSaved(LiteApi::IEditor*)));
    connect(m_verifyAct,SIGNAL(triggered()),this,SLOT(verify()));
    connect(m_formatAct,SIGNAL(triggered()),this,SLOT(format()));
    connect(m_compactAct,SIGNAL(triggered()),this,SLOT(compact()));
}

bool JsonEdit::verifyJson(LiteApi::IEditor *editor)
{
    LiteApi::ILiteEditor *ed = LiteApi::getLiteEditor(editor);
    if (!ed) {
        return false;
    }
    QByteArray data = ed->utf8Data();
    QJsonParseError error;
    QJsonDocument::fromJson(data, &error);
    // Qt 6.8 accepts only objects and arrays as documents. Keep top-level scalars valid.
    if (error.error == QJsonParseError::IllegalValue) {
        if (data.startsWith("\xEF\xBB\xBF")) {
            data.remove(0, 3);
        }
        const auto scalar = QJsonDocument::fromJson('[' + data + ']').array();
        if (scalar.size() == 1) {
            error.error = QJsonParseError::NoError;
        }
    }
    const bool ok = error.error == QJsonParseError::NoError || data.trimmed().isEmpty();
    ed->clearAllNavigateMark(LiteApi::EditorNavigateError, "Json");
    if (!ok) {
        const int line = data.left(error.offset).count('\n');
        ed->setNavigateHead(LiteApi::EditorNavigateError, "json verify error");
        ed->insertNavigateMark(line, LiteApi::EditorNavigateError, error.errorString(), "Json");
    } else {
        ed->setNavigateHead(LiteApi::EditorNavigateNormal,"json verify success");
    }
    return ok;
}

void JsonEdit::verify()
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (!editor || editor->mimeType() != "application/json") {
        return;
    }
    verifyJson(editor);
}

void JsonEdit::format()
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (!editor || editor->mimeType() != "application/json") {
        return;
    }
    if (!verifyJson(editor)) {
        return;
    }
    fmtEditor(editor,false);
}

void JsonEdit::compact()
{
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (!editor || editor->mimeType() != "application/json") {
        return;
    }
    if (!verifyJson(editor)) {
        return;
    }
    fmtEditor(editor,true);
}

static bool isJsonWhitespace(QChar ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

static QString formatJsonText(const QString &source, bool compact)
{
    // The caller validates the JSON. Retain its tokens, including escapes, key order and numeric spelling.
    QString output;
    output.reserve(source.size());
    int depth = 0;
    bool inString = false;
    bool escaped = false;
    QChar previous;
    qsizetype lastSignificant = 0;

    for (qsizetype i = 0; i < source.size(); ++i) {
        const QChar ch = source[i];
        if (inString) {
            output.append(ch);
            if (escaped) {
                escaped = false;
            } else if (ch == '\\') {
                escaped = true;
            } else if (ch == '"') {
                inString = false;
            }
            lastSignificant = i + 1;
            continue;
        }
        if (isJsonWhitespace(ch)) {
            continue;
        }
        if (!compact) {
            const bool openingBefore = previous == '[' || previous == '{';
            const bool closing = ch == ']' || ch == '}';
            if (closing) {
                --depth;
            }
            if (previous == ',' || (closing != openingBefore)) {
                output.append('\n');
                output.append(QString(depth * 4, ' '));
            } else if (previous == ':') {
                output.append(' ');
            }
            if (ch == '[' || ch == '{') {
                ++depth;
            }
        }
        output.append(ch);
        inString = ch == '"';
        previous = ch;
        lastSignificant = i + 1;
    }
    if (!compact) {
        output.append(QStringView(source).sliced(lastSignificant));
    }
    return output;
}

void JsonEdit::fmtEditor(LiteApi::IEditor *editor, bool compact)
{
    auto *liteEditor = LiteApi::getLiteEditor(editor);
    if (!liteEditor || editor->isReadOnly()) {
        return;
    }
    const bool save = !editor->isModified();
    liteEditor->loadTextUseDiff(formatJsonText(QString::fromUtf8(liteEditor->utf8Data()), compact));
    if (save) {
        m_liteApp->editorManager()->saveEditor(editor, false);
    }
}

void JsonEdit::editorCreated(LiteApi::IEditor *editor)
{
    if (editor->mimeType() != "application/json") {
        return;
    }
    LiteApi::ILiteEditor *ed = LiteApi::getLiteEditor(editor);
    if (!ed) {
        return;
    }
    ed->setLineWrap(true);
    ed->setEnableAutoIndentAction(false);

    const QList<QAction *> actions{m_verifyAct, m_formatAct, m_compactAct};
    if (auto *menu = LiteApi::getContextMenu(editor)) {
        menu->addSeparator();
        menu->addActions(actions);
    }
    LiteApi::addLanguageEditActions(editor, {m_formatAct});
    editor->widget()->addActions({m_verifyAct, m_compactAct});
}

void JsonEdit::editorSaved(LiteApi::IEditor *editor)
{
    if (editor->mimeType() != "application/json") {
        return;
    }
    verifyJson(editor);
}
