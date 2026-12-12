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

#include "liteeditorwidgetbase.h"
#include "qtc_texteditor/basetextdocumentlayout.h"
#include <QTextBlock>

int LiteEditorWidgetBase::trailingWhitespaces(const QString &text)
{
    int i = 0;
    while (i < text.size()) {
        if (!text.at(text.size()-1-i).isSpace())
            return i;
        ++i;
    }
    return i;
}

static void indentFromPreviousLine(const QTextBlock &block, const TextEditor::TabSettings &tabs)
{
    if (block.text().isEmpty()) return;
    auto previous = block.previous();
    while (previous.isValid() && previous.text().trimmed().isEmpty()) previous = previous.previous();
    if (!previous.isValid()) return;

    const auto previousLine = previous.text();
    const auto before = previousLine.trimmed();
    const auto current = block.text().trimmed();
    int column = tabs.indentationColumn(previousLine);
    if (before.endsWith('{') || before.endsWith('(')) column += tabs.m_tabSize;
    if (current.startsWith('}') || current.startsWith(')')) column -= tabs.m_tabSize;
    tabs.indentLine(block, qMax(0, column));
}

void LiteEditorWidgetBase::autoIndent()
{
    auto cursor = textCursor();
    auto block = document()->findBlock(cursor.selectionStart());
    const auto end = document()->findBlock(cursor.selectionEnd()).next();
    cursor.beginEditBlock();
    while (block.isValid() && block != end) {
        indentFromPreviousLine(block, tabSettings());
        block = block.next();
    }
    cursor.endEditBlock();
}

void LiteEditorWidgetBase::convertTabToSpaces()
{
    switchTabToSpace(true);
}

void LiteEditorWidgetBase::convertSpacesToTab()
{
    switchTabToSpace(false);
}

void LiteEditorWidgetBase::switchTabToSpace(bool tabtospace)
{
    if (hasBlockSelection()) {
         return;
    }
    QTextCursor cursor = this->textCursor();

    if (!cursor.hasSelection()) {
        return;
    }
    int pos = cursor.selectionStart();

    QString text = cursor.selectedText();
    QString transformedText = text;
    if (tabtospace) {
        transformedText.replace("\t",QString(m_nTabSize,' '));
    } else {
        transformedText.replace(QString(m_nTabSize,' '),"\t");
    }

    if (transformedText == text) {
        return;
    }

    cursor.insertText(transformedText);

    cursor.setPosition(pos);
    cursor.setPosition(pos+transformedText.length(), QTextCursor::KeepAnchor);
    this->setTextCursor(cursor);
}

void LiteEditorWidgetBase::indentBlock(QTextBlock block, bool bIndent)
{
    QTextCursor cursor(block);
    cursor.beginEditBlock();
    cursor.movePosition(QTextCursor::StartOfBlock);
    cursor.removeSelectedText();
    if (bIndent) {
        cursor.insertText(this->tabText());
    } else {
        QString text = block.text();
        if (!text.isEmpty()) {
            if (text.at(0) == '\t') {
                cursor.deleteChar();
            } else if (m_bTabUseSpace && text.startsWith(QString(m_nTabSize,' '))) {
                int count = m_nTabSize;
                while (count--) {
                    cursor.deleteChar();
                }
            } else if (text.at(0) == ' ') {
                cursor.deleteChar();
            }
        }
    }
    cursor.endEditBlock();
}

void LiteEditorWidgetBase::indentCursor(QTextCursor cur, bool bIndent)
{
   cur.beginEditBlock();
    if (bIndent) {
        cur.insertText(this->tabText());
    } else {
        QString text = cur.block().text();
        int pos = cur.positionInBlock()-1;
        if (pos >= 0) {
            if (text.at(pos) == '\t') {
                cur.deletePreviousChar();
            } else if (m_bTabUseSpace &&
                       (pos-m_nTabSize+1 >= 0) &&
                       (text.mid(pos-m_nTabSize+1,m_nTabSize) == QString(m_nTabSize,' '))) {
                int count = m_nTabSize;
                while (count--) {
                    cur.deletePreviousChar();
                }
            } else if (text.at(pos) == ' ') {
                cur.deletePreviousChar();
            }
       }
    }
    cur.endEditBlock();
}

void LiteEditorWidgetBase::indentText(QTextCursor cur,bool bIndent)
{
    QTextDocument *doc = document();
    cur.beginEditBlock();
    if (!cur.hasSelection()) {
        indentCursor(cur,bIndent);
    } else {
        QTextBlock block = doc->findBlock(cur.selectionStart());
        QTextBlock end = doc->findBlock(cur.selectionEnd());
        if (end.position() == cur.selectionEnd()) {
            end = end.previous();
        }
        if (block == end && cur.selectionStart() != block.position() ) {
            cur.removeSelectedText();

            if (bIndent) {
                cur.insertText(this->tabText());
            }
            goto end;
        }
        bool bResetPos = bIndent && cur.selectionStart() == block.position();
        bool bStart = cur.position() == cur.selectionStart();
        int startPos = cur.selectionStart();

        do {
            indentBlock(block,bIndent);
            block = block.next();
        } while (block.isValid() && block.position() <= end.position());
        int endPos = cur.selectionEnd();
        if (bResetPos) {
            if (bStart) {
                cur.setPosition(endPos);
                cur.movePosition(QTextCursor::Left,QTextCursor::KeepAnchor,endPos-startPos);
            } else {
                cur.setPosition(startPos);
                cur.movePosition(QTextCursor::Right,QTextCursor::KeepAnchor,endPos-startPos);
            }
        }
    }
end:
    cur.endEditBlock();
    setTextCursor(cur);
}

QString LiteEditorWidgetBase::tabText(int n) const
{
    if (m_bTabUseSpace) {
        return QString(m_nTabSize*n,' ');
    }
    return QString(n,'\t');
}

void LiteEditorWidgetBase::indentEnter(QTextCursor cur)
{
    QTextBlock block = cur.block();
    if (block.isValid() && block.next().isValid() && !block.next().isVisible()) {
        unfold();
    }
    int pos = cur.position()-cur.block().position();
    QString text = cur.block().text();
    int i = 0;
    int tab = 0;
    int space = 0;
    QString inText = "\n";
    while (i < pos) {
        if (!text.at(i).isSpace())
            break;
        if (text.at(i) == ' ') {
            space++;
        } else if (text.at(i) == '\t') {
            tab++;
        }
        i++;
    }
    if (tab == 0) {
        tab += space/m_nTabSize;
        inText += QString(m_nTabSize*tab,' ');
    } else {
        tab += space/m_nTabSize;
        inText += this->tabText(tab);
    }
    if (!text.isEmpty()) {
        if (pos >= text.size()) {
            const QChar ch = text.at(text.size()-1);
            if (ch == '{' || ch == '(') {
                inText += this->tabText();
            }
        } else if (pos >= 1 && pos < text.size()) {
            const QChar l = text.at(pos-1);
            const QChar r = text.at(pos);
            if ( (l == '{' && r == '}') ||
                 (l == '(' && r== ')') ) {
                cur.beginEditBlock();
                cur.insertText(inText);
                int pos = cur.position();
                cur.insertText(inText);
                cur.setPosition(pos);
                this->setTextCursor(cur);
                cur.insertText(this->tabText());
                cur.endEditBlock();
                return;
            }
        }
    }
    cur.beginEditBlock();
    cur.insertText(inText);
    cur.endEditBlock();
    ensureCursorVisible();
}

void LiteEditorWidgetBase::cleanWhitespace(bool wholeDocument)
{
    QTextCursor cursor = this->textCursor();
    bool hasSelection = cursor.hasSelection();
    QTextCursor copyCursor = cursor;
    copyCursor.setVisualNavigation(false);
    if (wholeDocument || !hasSelection) {
        copyCursor.select(QTextCursor::Document);
    }
    copyCursor.beginEditBlock();
    cleanWhitespace(copyCursor, true);
    if (wholeDocument && !hasSelection)
        ensureFinalNewLine(copyCursor);
    copyCursor.endEditBlock();
}

void LiteEditorWidgetBase::cleanWhitespace(QTextCursor &cursor, bool inEntireDocument)
{
    QTextDocument *document = this->document();
    TextEditor::BaseTextDocumentLayout *documentLayout = qobject_cast<TextEditor::BaseTextDocumentLayout*>(document->documentLayout());
    Q_ASSERT(cursor.visualNavigation() == false);

    QTextBlock block = document->findBlock(cursor.selectionStart());
    QTextBlock end;
    if (cursor.hasSelection())
        end = document->findBlock(cursor.selectionEnd()-1).next();

    while (block.isValid() && block != end) {
        if (inEntireDocument || block.revision() != documentLayout->lastSaveRevision) {
            QString blockText = block.text();
            if (int trailing = trailingWhitespaces(blockText)) {
                cursor.setPosition(block.position() + block.length() - 1);
                cursor.movePosition(QTextCursor::PreviousCharacter, QTextCursor::KeepAnchor, trailing);
                cursor.removeSelectedText();
            }
        }

        block = block.next();
    }
}

void LiteEditorWidgetBase::ensureFinalNewLine(QTextCursor &cursor)
{
    cursor.movePosition(QTextCursor::End, QTextCursor::MoveAnchor);
    bool emptyFile = !cursor.movePosition(QTextCursor::PreviousCharacter, QTextCursor::KeepAnchor);

    if (!emptyFile && cursor.selectedText().at(0) != QChar::ParagraphSeparator)
    {
        cursor.movePosition(QTextCursor::End, QTextCursor::MoveAnchor);
        cursor.insertText(QLatin1String("\n"));
    }
}

const TextEditor::TabSettings &LiteEditorWidgetBase::tabSettings() const
{
    TextEditor::BaseTextDocumentLayout *layout = (TextEditor::BaseTextDocumentLayout*)this->document()->documentLayout();
    return layout->m_tabSettings;
}
