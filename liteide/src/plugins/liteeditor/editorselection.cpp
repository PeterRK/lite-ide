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

void LiteEditorWidgetBase::maybeSelectLine()
{
    QTextCursor cursor = textCursor();
    if (!cursor.hasSelection()) {
        const QTextBlock &block = cursor.block();
        if (block.next().isValid()) {
            cursor.setPosition(block.position());
            cursor.setPosition(block.next().position(), QTextCursor::KeepAnchor);
        } else {
            cursor.movePosition(QTextCursor::EndOfBlock);
            cursor.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
            cursor.movePosition(QTextCursor::PreviousCharacter, QTextCursor::KeepAnchor);
        }
        setTextCursor(cursor);
    }
}

void LiteEditorWidgetBase::duplicate()
{
    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();
    if (cursor.hasSelection()) {
        QString text = cursor.selectedText();
        int start = cursor.selectionStart();
        int end = cursor.selectionEnd();
        cursor.setPosition(end);
        cursor.insertText(text);
        cursor.setPosition(start,QTextCursor::MoveAnchor);
        cursor.setPosition(end,QTextCursor::KeepAnchor);
    } else {
        int pos = cursor.positionInBlock();
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        QString text = cursor.selectedText();
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
        int start = cursor.position();
        cursor.insertText(text);
        cursor.setPosition(start);
        cursor.movePosition(QTextCursor::Right,QTextCursor::MoveAnchor,pos);
    }
    cursor.endEditBlock();
    setTextCursor(cursor);
}

void LiteEditorWidgetBase::cutLine()
{
    maybeSelectLine();
    QPlainTextEdit::cut();
}

void LiteEditorWidgetBase::copyLine()
{
    QTextCursor prevCursor = textCursor();
    maybeSelectLine();
    copy();
    setTextCursor(prevCursor);
}

// A selection ending at column zero excludes the next line.
static QTextBlock lastSelectedLine(const QTextCursor &cursor)
{
    return cursor.document()->findBlock(qMax(cursor.selectionStart(), cursor.selectionEnd() - 1));
}

void LiteEditorWidgetBase::deleteLine()
{
    auto cursor = textCursor();
    const auto first = document()->findBlock(cursor.selectionStart());
    const auto last = lastSelectedLine(cursor);
    if (first == document()->lastBlock() && first.length() == 1) return;
    const auto next = last.next();
    int start = first.position();
    if (!next.isValid() && start > 0) --start;
    cursor.setPosition(start);
    cursor.setPosition(next.isValid() ? next.position() : document()->characterCount() - 1, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    setTextCursor(cursor);
}

void LiteEditorWidgetBase::deleteEndOfWord()
{
    moveCursor(QTextCursor::EndOfWord, QTextCursor::KeepAnchor);
    textCursor().removeSelectedText();
    setTextCursor(textCursor());
}

void LiteEditorWidgetBase::moveLineUpDown(bool up)
{
    QTextCursor move = textCursor();
    const int anchor = move.anchor();
    const int position = move.position();
    const auto first = document()->findBlock(move.selectionStart());
    const auto last = lastSelectedLine(move);
    const auto adjacent = up ? first.previous() : last.next();
    if (!adjacent.isValid()) return;
    // The empty block after a final newline is the file terminator.
    const auto bottom = up ? last : adjacent;
    if (bottom == document()->lastBlock() && bottom.length() == 1) return;

    const int start = first.position();
    const int end = last.position() + last.length() - 1;
    const int shift = up ? -adjacent.length() : adjacent.length();
    const QString line = adjacent.text();
    move.setVisualNavigation(false);
    if (m_moveLineUndoHack)
        move.joinPreviousEditBlock();
    else
        move.beginEditBlock();

    // Move only the neighboring line, including exactly one separator.
    if (up) {
        move.setPosition(start + shift);
        move.setPosition(start, QTextCursor::KeepAnchor);
        move.removeSelectedText();
        move.setPosition(end + shift);
        move.insertText('\n' + line);
    } else {
        move.setPosition(end);
        move.setPosition(end + shift, QTextCursor::KeepAnchor);
        move.removeSelectedText();
        move.setPosition(start);
        move.insertText(line + '\n');
    }
    move.endEditBlock();

    const int limit = document()->characterCount() - 1;
    move.setPosition(qMin(anchor + shift, limit));
    move.setPosition(qMin(position + shift, limit), QTextCursor::KeepAnchor);
    setTextCursor(move);
    m_moveLineUndoHack = true;
}

void LiteEditorWidgetBase::copyLineUpDown(bool up)
{
    QTextCursor cursor = textCursor();
    QTextCursor move = cursor;
    move.beginEditBlock();

    bool hasSelection = cursor.hasSelection();

    if (hasSelection) {
        move.setPosition(cursor.selectionStart());
        move.movePosition(QTextCursor::StartOfBlock);
        move.setPosition(cursor.selectionEnd(), QTextCursor::KeepAnchor);
        move.movePosition(move.atBlockStart() ? QTextCursor::Left: QTextCursor::EndOfBlock,
                          QTextCursor::KeepAnchor);
    } else {
        move.movePosition(QTextCursor::StartOfBlock);
        move.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    }

    QString text = move.selectedText();

    if (up) {
        move.setPosition(cursor.selectionStart());
        move.movePosition(QTextCursor::StartOfBlock);
        move.insertBlock();
        move.movePosition(QTextCursor::Left);
    } else {
        move.movePosition(QTextCursor::EndOfBlock);
        if (move.atBlockStart()) {
            move.movePosition(QTextCursor::NextBlock);
            move.insertBlock();
            move.movePosition(QTextCursor::Left);
        } else {
            move.insertBlock();
        }
    }

    int start = move.position();
    move.clearSelection();
    move.insertText(text);
    int end = move.position();

    move.setPosition(start);
    move.setPosition(end, QTextCursor::KeepAnchor);

    move.endEditBlock();

    setTextCursor(move);
}

void LiteEditorWidgetBase::joinLines()
{
    auto cursor = textCursor();
    const auto first = document()->findBlock(cursor.selectionStart());
    auto last = lastSelectedLine(cursor);
    if (last == first) last = first.next();
    if (!last.isValid()) return;
    if (last == document()->lastBlock() && last.length() == 1) last = last.previous();
    if (last == first) return;

    // Avoid copying the growing joined line on every pass.
    const auto isSpaceAt = [this](int position) {
        const auto ch = document()->characterAt(position);
        return ch == ' ' || ch == '\t';
    };
    // Removing an empty line can invalidate its QTextBlock. Reacquire it by number.
    const int firstLine = first.blockNumber();
    cursor.beginEditBlock();
    for (int line = last.blockNumber(); line > firstLine; --line) {
        const auto block = document()->findBlockByNumber(line);
        const auto previous = block.previous();
        int start = block.position() - 1;
        int end = block.position();
        while (start > previous.position() && isSpaceAt(start - 1)) --start;
        while (isSpaceAt(end)) ++end;
        cursor.setPosition(start);
        cursor.setPosition(end, QTextCursor::KeepAnchor);
        if (start > previous.position() && end < block.position() + block.length() - 1) cursor.insertText(" ");
        else cursor.removeSelectedText();
    }
    cursor.endEditBlock();
    setTextCursor(cursor);
}

void LiteEditorWidgetBase::deleteStartOfWord()
{
    moveCursor(QTextCursor::StartOfWord, QTextCursor::KeepAnchor);
    textCursor().removeSelectedText();
    setTextCursor(textCursor());
}

void LiteEditorWidgetBase::moveLineUp()
{
    moveLineUpDown(true);
}

void LiteEditorWidgetBase::moveLineDown()
{
    moveLineUpDown(false);
}

void LiteEditorWidgetBase::copyLineUp()
{
    copyLineUpDown(true);
}

void LiteEditorWidgetBase::copyLineDown()
{
    copyLineUpDown(false);
}

void LiteEditorWidgetBase::insertLineBefore()
{
    QTextCursor cur = this->textCursor();
    if (!cur.movePosition(QTextCursor::PreviousBlock)) {
        cur.movePosition(QTextCursor::Start);
        cur.insertBlock();
        cur.movePosition(QTextCursor::Start);
        setTextCursor(cur);
        return;
    }
    cur.movePosition(QTextCursor::EndOfBlock);

    if (m_autoIndent) {
        indentEnter(cur);
    } else {
        cur.insertText("\n");
    }

    this->setTextCursor(cur);
}

void LiteEditorWidgetBase::insertLineAfter()
{
    QTextCursor cur = this->textCursor();
    cur.movePosition(QTextCursor::EndOfLine);
    if (m_autoIndent) {
        indentEnter(cur);
    } else {
        cur.insertText("\n");
    }
    this->setTextCursor(cur);
}

bool LiteEditorWidgetBase::findPrevBlock(QTextCursor &cursor, int indent, const QString &skip) const
{
    QTextBlock block = cursor.block().previous();
    while(block.isValid()) {
        TextEditor::TextBlockUserData *data = TextEditor::BaseTextDocumentLayout::testUserData(block);
        if (data && data->foldingIndent() == indent) {
            QString text = block.text().trimmed();
            if (text.isEmpty() || text.startsWith(skip)) {
                block = block.previous();
                continue;
            }
            cursor.setPosition(block.position());
            return true;
        }
        block = block.previous();
    }
    return false;
}

bool LiteEditorWidgetBase::findStartBlock(QTextCursor &cursor, int indent) const
{
    QTextBlock block = cursor.block();
    while(block.isValid()) {
        TextEditor::TextBlockUserData *data = TextEditor::BaseTextDocumentLayout::testUserData(block);
        if (data && data->foldingIndent() == indent) {
            cursor.setPosition(block.position());
            return true;
        }
        block = block.previous();
    }
    return false;
}


bool LiteEditorWidgetBase::findEndBlock(QTextCursor &cursor, int indent) const
{
    QTextBlock block = cursor.block().next();
    while(block.isValid()) {
        TextEditor::TextBlockUserData *data = TextEditor::BaseTextDocumentLayout::testUserData(block);
        if (data && data->foldingIndent() == indent) {
            cursor.setPosition(block.previous().position());
            return true;
        }
        block = block.next();
    }
    return false;
}

bool LiteEditorWidgetBase::findNextBlock(QTextCursor &cursor, int indent, const QString &skip) const
{
    QTextBlock block = cursor.block().next();
    while(block.isValid()) {
        TextEditor::TextBlockUserData *data = TextEditor::BaseTextDocumentLayout::testUserData(block);
        if (data && data->foldingIndent() == indent) {
            QString text = block.text().trimmed();
            if (text.isEmpty() || text.startsWith(skip)) {
                block = block.next();
                continue;
            }
            cursor.setPosition(block.position());
            return true;
        }
        block = block.next();
    }
    return false;
}


void LiteEditorWidgetBase::gotoPrevBlock()
{
    QTextCursor cursor = this->textCursor();
    if (!findPrevBlock(cursor,0)) {
        cursor.movePosition(QTextCursor::Start);
    }
    this->setTextCursor(cursor);
}

void LiteEditorWidgetBase::gotoNextBlock()
{
    QTextCursor cursor = this->textCursor();
    if (!findNextBlock(cursor,0)) {
        cursor.movePosition(QTextCursor::End);
    }
    this->setTextCursor(cursor);
}

void LiteEditorWidgetBase::selectBlock()
{
    QTextCursor cursor = this->textCursor();
    if (!findStartBlock(cursor,0)) {
        return;
    }
    QTextCursor end = this->textCursor();
    if (!findEndBlock(end,0)) {
        return;
    }
    cursor.setPosition(end.position()+end.block().length()-1,QTextCursor::KeepAnchor);
    this->setTextCursor(cursor);
}

static QString QString_toUpper(const QString &str)
{
    return str.toUpper();
}

static QString QString_toLower(const QString &str)
{
    return str.toLower();
}

void LiteEditorWidgetBase::convertCaseUpper()
{
    this->transformSelection(QString_toUpper);
}

void LiteEditorWidgetBase::convertCaseLower()
{
    this->transformSelection(QString_toLower);
}

void LiteEditorWidgetBase::clearBlockSelection()
{
    if (m_inBlockSelectionMode) {
        m_inBlockSelectionMode = false;
        m_blockSelection.clear();
        QTextCursor cursor = this->textCursor();
        cursor.clearSelection();
        setTextCursor(cursor);
    }
}

QString LiteEditorWidgetBase::copyBlockSelection() const
{
    QString selection;
    if (!m_inBlockSelectionMode)
        return selection;
    const TextEditor::TabSettings &ts = this->tabSettings();
    QTextBlock block = m_blockSelection.firstBlock.block();
    QTextBlock lastBlock = m_blockSelection.lastBlock.block();
    bool textInserted = false;
    for (;;) {
        if (textInserted)
            selection += QLatin1Char('\n');
        textInserted = true;

        QString text = block.text();
        int startOffset = 0;
        int startPos = ts.positionAtColumn(text, m_blockSelection.firstVisualColumn, &startOffset);
        int endOffset = 0;
        int endPos = ts.positionAtColumn(text, m_blockSelection.lastVisualColumn, &endOffset);

        if (startPos == endPos) {
            selection += QString(endOffset - startOffset, QLatin1Char(' '));
        } else {
            if (startOffset < 0)
                selection += QString(-startOffset, QLatin1Char(' '));
            if (endOffset < 0)
                --endPos;
            selection += text.mid(startPos, endPos - startPos);
            if (endOffset < 0)
                selection += QString(ts.m_tabSize + endOffset, QLatin1Char(' '));
            else if (endOffset > 0)
                selection += QString(endOffset, QLatin1Char(' '));
        }
        if (block == lastBlock)
            break;

        block = block.next();
    }
    return selection;
}

void LiteEditorWidgetBase::removeBlockSelection(const QString &text)
{
    QTextCursor cursor = this->textCursor();
    if (!cursor.hasSelection() || !m_inBlockSelectionMode)
        return;

    int cursorPosition = cursor.selectionStart();
    cursor.clearSelection();
    cursor.beginEditBlock();

    const TextEditor::TabSettings &ts = this->tabSettings();
    QTextBlock block = m_blockSelection.firstBlock.block();
    QTextBlock lastBlock = m_blockSelection.lastBlock.block();
    for (;;) {
        QString text = block.text();
        int startOffset = 0;
        int startPos = ts.positionAtColumn(text, m_blockSelection.firstVisualColumn, &startOffset);
        int endOffset = 0;
        int endPos = ts.positionAtColumn(text, m_blockSelection.lastVisualColumn, &endOffset);

        cursor.setPosition(block.position() + startPos);
        cursor.setPosition(block.position() + endPos, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();

        if (startOffset < 0)
            cursor.insertText(QString(ts.m_tabSize + startOffset, QLatin1Char(' ')));
        if (endOffset < 0)
            cursor.insertText(QString(-endOffset, QLatin1Char(' ')));

        if (block == lastBlock)
            break;
        block = block.next();
    }

    cursor.setPosition(cursorPosition);
    if (!text.isEmpty())
        cursor.insertText(text);
    cursor.endEditBlock();
    this->setTextCursor(cursor);
}

void LiteEditorWidgetBase::handleBlockSelection(int diff_row, int diff_col)
{
    if (!m_inBlockSelectionMode) {
        m_blockSelection.fromSelection(this->tabSettings(), textCursor());
        m_inBlockSelectionMode = true;
    }

    m_blockSelection.moveAnchor(m_blockSelection.anchorBlockNumber() + diff_row,
                                   m_blockSelection.anchorColumnNumber() + diff_col);
    setTextCursor(m_blockSelection.selection(this->tabSettings()));

    viewport()->update();
}

void LiteEditorWidgetBase::copy()
{
    if (!textCursor().hasSelection())
        return;

    QPlainTextEdit::copy();
}

void LiteEditorWidgetBase::paste()
{
    if (m_inBlockSelectionMode)
        removeBlockSelection();
    QPlainTextEdit::paste();
}

void LiteEditorWidgetBase::cut()
{
    if (m_inBlockSelectionMode) {
        copy();
        removeBlockSelection();
        return;
    }
    QPlainTextEdit::cut();
}

void LiteEditorWidgetBase::selectAll()
{
    this->clearBlockSelection();
    QPlainTextEdit::selectAll();
}

bool LiteEditorWidgetBase::hasBlockSelection() const
{
    return m_inBlockSelectionMode;
}

void LiteEditorWidgetBase::transformSelection(TransformationMethod method)
{
    if (hasBlockSelection()) {
         transformBlockSelection(method);
         return;
    }
    auto cursor = textCursor();
    const bool selected = cursor.hasSelection();
    const bool reversed = cursor.position() < cursor.anchor();
    const int position = cursor.position();
    if (!selected) cursor.select(QTextCursor::WordUnderCursor);

    const QString text = cursor.selectedText();
    const QString transformed = method(text);
    if (transformed == text) return;

    const int start = cursor.selectionStart();
    cursor.insertText(transformed);
    const int end = cursor.position();
    if (selected) {
        // Unicode case conversion can change the UTF-16 length of the selection.
        cursor.setPosition(reversed ? end : start);
        cursor.setPosition(reversed ? start : end, QTextCursor::KeepAnchor);
    } else {
        cursor.setPosition(qMin(position, end));
    }
    setTextCursor(cursor);
}

void LiteEditorWidgetBase::transformBlockSelection(TransformationMethod method)
{
    const auto selection = m_blockSelection;
    const auto &tabs = tabSettings();
    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();
    // Work on each visual span separately. A length change on one line must
    // not shift replacements on subsequent lines or alter text between spans.
    for (auto block = selection.firstBlock.block(); block.isValid(); block = block.next()) {
        const QString line = block.text();
        const int first = tabs.positionAtColumn(line, selection.firstVisualColumn);
        const int last = tabs.positionAtColumn(line, selection.lastVisualColumn);
        const QString text = line.mid(first, last - first);
        const QString transformed = method(text);
        if (transformed != text) {
            cursor.setPosition(block.position() + first);
            cursor.setPosition(block.position() + last, QTextCursor::KeepAnchor);
            cursor.insertText(transformed);
        }
        if (block == selection.lastBlock.block()) break;
    }
    cursor.endEditBlock();
    m_blockSelection = selection;
    m_inBlockSelectionMode = true;
    setTextCursor(m_blockSelection.selection(tabs));
    viewport()->update();
}
