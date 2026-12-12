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
#include <QKeyEvent>
#include <QScrollBar>
#include <QTextBlock>

void LiteEditorWidgetBase::handleHomeKey(bool anchor)
{
    QTextCursor cursor = textCursor();
    QTextCursor::MoveMode mode = QTextCursor::MoveAnchor;

    if (anchor)
        mode = QTextCursor::KeepAnchor;

    const int initpos = cursor.position();
    int pos = cursor.block().position();
    QChar character = characterAt(pos);
    const QLatin1Char tab = QLatin1Char('\t');

    while (character == tab || character.category() == QChar::Separator_Space) {
        ++pos;
        if (pos == initpos)
            break;
        character = characterAt(pos);
    }

    // Go to the start of the block when we're already at the start of the text
    if (pos == initpos)
        pos = cursor.block().position();

    cursor.setPosition(pos, mode);
    setTextCursor(cursor);
}

QString LiteEditorWidgetBase::autoCompleteSurroundText(QTextCursor &cursor, const QString &textToInsert) const
{
    if (textToInsert == QLatin1String("("))
        return cursor.selectedText() + QLatin1Char(')');
    if (textToInsert == QLatin1String("{")) {
        //If the text span multiple lines, insert on different lines
        QString str = cursor.selectedText();
        if (str.contains(QChar::ParagraphSeparator)) {
            //Also, try to simulate auto-indent
            str = (str.startsWith(QChar::ParagraphSeparator) ? QString() : QString(QChar::ParagraphSeparator)) +
                  str;
            if (str.endsWith(QChar::ParagraphSeparator))
                str += QLatin1Char('}') + QString(QChar::ParagraphSeparator);
            else
                str += QString(QChar::ParagraphSeparator) + QLatin1Char('}');
        } else {
            str += QLatin1Char('}');
        }
        return str;
    }
    if (textToInsert == QLatin1String("["))
        return cursor.selectedText() + QLatin1Char(']');
    if (textToInsert == QLatin1String("\""))
        return cursor.selectedText() + QLatin1Char('"');
    if (textToInsert == QLatin1String("'"))
        return cursor.selectedText() + QLatin1Char('\'');
    return "";
}

static void countBracket(QChar open, QChar close, QChar c, int *errors, int *stillopen)
{
    if (c == open)
        ++*stillopen;
    else if (c == close)
        --*stillopen;

    if (*stillopen < 0) {
        *errors += -1 * (*stillopen);
        *stillopen = 0;
    }
}

static void countBrackets(QTextCursor cursor,
                          int from,
                          int end,
                          QChar open,
                          QChar close,
                          int *errors,
                          int *stillopen)
{
    cursor.setPosition(from);
    QTextBlock block = cursor.block();
    while (block.isValid() && block.position() < end) {
        TextEditor::Parentheses parenList = TextEditor::BaseTextDocumentLayout::parentheses(block);
        if (!parenList.isEmpty() && !TextEditor::BaseTextDocumentLayout::ifdefedOut(block)) {
            for (int i = 0; i < parenList.count(); ++i) {
                TextEditor::Parenthesis paren = parenList.at(i);
                int position = block.position() + paren.pos;
                if (position < from || position >= end)
                    continue;
                countBracket(open, close, paren.chr, errors, stillopen);
            }
        }
        block = block.next();
    }
}


bool LiteEditorWidgetBase::checkIsMatchBraces(QTextCursor &cursor, const QString &textToInsert) const
{
    const QChar character = textToInsert.at(0);
    const QString parentheses1 = QLatin1String("()");
    const QString parentheses2 = QLatin1String("[]");
    const QString parentheses3 = QLatin1String("{}");
    if (parentheses1.contains(character) ||
            parentheses2.contains(character) ||
            parentheses3.contains(character) ) {
        QTextCursor tmp= cursor;
        bool foundBlockStart = TextEditor::TextBlockUserData::findPreviousBlockOpenParenthesis(&tmp);
        int blockStart = foundBlockStart ? tmp.position() : 0;
        tmp = cursor;
        bool foundBlockEnd = TextEditor::TextBlockUserData::findNextBlockClosingParenthesis(&tmp);
        int blockEnd = foundBlockEnd ? tmp.position() : (cursor.document()->characterCount() - 1);
        QChar openChar;
        QChar closeChar;
        if (parentheses1.contains(character)) {
            openChar = QLatin1Char('(');
            closeChar = QLatin1Char(')');
        } else {
            if (parentheses2.contains(character)) {
                openChar = QLatin1Char('[');
                closeChar = QLatin1Char(']');
            } else if (parentheses3.contains(character)) {
                openChar = QLatin1Char('{');
                closeChar = QLatin1Char('}');
            }
            if (cursor.document()->blockCount() < 5000) {
                blockStart = 0;
                blockEnd = cursor.document()->characterCount()-1;
            } else {
                blockStart = cursor.block().position();
                blockEnd = cursor.block().position()+cursor.block().length();
            }
        }
        int errors = 0;
        int stillopen = 0;
        countBrackets(cursor, blockStart, blockEnd, openChar, closeChar, &errors, &stillopen);
        int errorsBeforeInsertion = errors + stillopen;
        errors = 0;
        stillopen = 0;
        countBrackets(cursor, blockStart, cursor.position(), openChar, closeChar, &errors, &stillopen);
        countBracket(openChar, closeChar, character, &errors, &stillopen);
        countBrackets(cursor, cursor.position(), blockEnd, openChar, closeChar, &errors, &stillopen);
        int errorsAfterInsertion = errors + stillopen;
        if (errorsAfterInsertion < errorsBeforeInsertion)
            return false; // insertion fixes parentheses or bracket errors, do not auto complete
    }
    return true;
}

bool LiteEditorWidgetBase::autoBackspace(QTextCursor &cursor)
{
    int pos = cursor.position();
    if (pos == 0)
        return false;

    if (this->m_textLexer->isInComment(cursor)) {
        return false;
    }

//    QTextCursor c = cursor;
//    c.setPosition(pos - 1);

    QTextDocument *doc = cursor.document();
    const QChar lookAhead = doc->characterAt(pos);
    const QChar lookBehind = doc->characterAt(pos - 1);


//    const QChar lookFurtherBehind = doc->characterAt(pos - 2);

    if ( (lookBehind == QLatin1Char('(') && lookAhead == QLatin1Char(')')) ||
         (lookBehind == QLatin1Char('[') && lookAhead == QLatin1Char(']')) ||
         (lookBehind == QLatin1Char('{') && lookAhead == QLatin1Char('}')) ) {
        if (m_textLexer->isInString(cursor)) {
            return false;
        }
    } else if ( (lookBehind == QLatin1Char('\"') && lookAhead == QLatin1Char('\"')) ||
               (lookBehind == QLatin1Char('\'') && lookAhead == QLatin1Char('\'')) ||
                (lookBehind == QLatin1Char('`') && lookAhead == QLatin1Char('`'))) {

        if (!this->m_bLastBraces) {
            int bpos = cursor.positionInBlock();
            if (bpos > 1) {
                if (bpos >= 2) {
                    QChar ch = doc->characterAt(pos-2);
                    if (ch.isLetterOrNumber()) {
                        return false;
                    }
                }
            }
        }
        if (!this->m_textLexer->isLangSupport()) {
            return false;
        }
        if (!this->m_textLexer->stringQuoteList().contains(lookAhead)) {
            return false;
        }
        if(!m_textLexer->isInEmptyString(cursor)) {
             return false;
        }
    } else {
        return false;
    }

    const QChar character = lookBehind;
    if (character == QLatin1Char('(') ||
            character == QLatin1Char('[') ||
            character == QLatin1Char('{') ) {

        QTextCursor tmp = cursor;
        TextEditor::TextBlockUserData::findPreviousBlockOpenParenthesis(&tmp);
        int blockStart = tmp.isNull() ? 0 : tmp.position();
        tmp = cursor;
        TextEditor::TextBlockUserData::findNextBlockClosingParenthesis(&tmp);
        int blockEnd = tmp.isNull() ? (cursor.document()->characterCount()-1) : tmp.position();
        QChar openChar = character;
        QChar closeChar;
        if (openChar == QLatin1Char('(')) {
            closeChar = ')';
        } else  {
            if (openChar == QLatin1Char('[')) {
                closeChar = ']';
            } else {
                closeChar = '}';
            }
            if (cursor.document()->blockCount() < 5000) {
                blockStart = 0;
                blockEnd = cursor.document()->characterCount()-1;
            } else {
                blockStart = cursor.block().position();
                blockEnd = cursor.block().position()+cursor.block().length();
            }
        }

        int errors = 0;
        int stillopen = 0;
        countBrackets(cursor, blockStart, blockEnd, openChar, closeChar, &errors, &stillopen);
        int errorsBeforeDeletion = errors + stillopen;
        errors = 0;
        stillopen = 0;
        countBrackets(cursor, blockStart, pos - 1, openChar, closeChar, &errors, &stillopen);
        countBrackets(cursor, pos, blockEnd, openChar, closeChar, &errors, &stillopen);
        int errorsAfterDeletion = errors + stillopen;
        if (errorsAfterDeletion < errorsBeforeDeletion)
            return false; // insertion fixes parentheses or bracket errors, do not auto complete
    }


//    if    ((lookBehind == QLatin1Char('(') && lookAhead == QLatin1Char(')'))
//        || (lookBehind == QLatin1Char('[') && lookAhead == QLatin1Char(']'))
//        || (lookBehind == QLatin1Char('`') && lookAhead == QLatin1Char('`'))
//        || (lookBehind == QLatin1Char('"') && lookAhead == QLatin1Char('"')
//            && lookFurtherBehind != QLatin1Char('\\'))
//        || (lookBehind == QLatin1Char('\'') && lookAhead == QLatin1Char('\'')
//            && lookFurtherBehind != QLatin1Char('\\'))) {
         cursor.beginEditBlock();
         cursor.deleteChar();
         cursor.deletePreviousChar();
         cursor.endEditBlock();
         return true;
//    }
//    return false;
}

void LiteEditorWidgetBase::keyPressEvent(QKeyEvent *e)
{
    if ((e->modifiers() & Qt::ControlModifier) && e->key() == Qt::Key_S) {
        return;
    }
#ifdef Q_OS_MAC
    if ((e->modifiers() & Qt::ControlModifier) && e->key() == ',') {
        return;
    }
#endif
    if (e->key() == Qt::Key_Insert ) {
        if (e->modifiers() == Qt::NoModifier) {
            this->setOverwriteMode(!this->overwriteMode());
            emit overwriteModeChanged(this->overwriteMode());
            return;
        } else if (e->modifiers() == Qt::ControlModifier) {
            this->copyLine();
            return;
        }
        QPlainTextEdit::keyPressEvent(e);
        return;
    }
    hideTipText();
    this->m_moveLineUndoHack = false;
    if (isReadOnly()) {
        QPlainTextEdit::keyPressEvent(e);
        return;
    }

    if (handleEditingKey(e) || handleNavigationKey(e)) return;

    if (m_inBlockSelectionMode) {
        QString text = e->text();
        if (!text.isEmpty() && (text.at(0).isPrint() || text.at(0) == QLatin1Char('\t'))) {
            removeBlockSelection();
        }
    }

    if (!handleQuoteKey(e) && !handleBracketKey(e))
        QPlainTextEdit::keyPressEvent(e);
}

bool LiteEditorWidgetBase::handleEditingKey(QKeyEvent *e)
{
    if (e == QKeySequence::Cut) {
        cut();
        e->accept();
        return true;
    } else if (e == QKeySequence::Delete || e->key() == Qt::Key_Backspace) {
        if (m_inBlockSelectionMode) {
            removeBlockSelection();
            e->accept();
            return true;
        }
    } else if (e == QKeySequence::Paste) {
        paste();
        e->accept();
        return true;
    } else if (e == QKeySequence::SelectAll) {
        selectAll();
        e->accept();
        return true;
    }

    if (e->key() == Qt::Key_Enter || e->key() == Qt::Key_Return) {
        if (e->modifiers() == Qt::NoModifier) {
            if (m_autoIndent) {
                indentEnter(textCursor());
                return true;
            }
        } else if (e->modifiers() & Qt::ControlModifier) {
            if (e->modifiers() & Qt::ShiftModifier) {
                insertLineBefore();
            } else {
                insertLineAfter();
            }
            return true;
        } else if (e->modifiers() & Qt::ShiftModifier) {
            QTextCursor cur = this->textCursor();
            if (m_autoIndent) {
                indentEnter(cur);
            } else {
                cur.insertText("\n");
            }
            this->setTextCursor(cur);
            return true;
        }
    }
    return false;
}

bool LiteEditorWidgetBase::handleNavigationKey(QKeyEvent *e)
{
    if (e == QKeySequence::MoveToStartOfBlock
            || e == QKeySequence::SelectStartOfBlock){
        if ((e->modifiers() & (Qt::AltModifier | Qt::ShiftModifier)) == (Qt::AltModifier | Qt::ShiftModifier)) {
            e->accept();
            return true;
        }
        handleHomeKey(e == QKeySequence::SelectStartOfBlock);
        e->accept();
        return true;
    } else if (e == QKeySequence::MoveToStartOfLine
               || e == QKeySequence::SelectStartOfLine){
        if ((e->modifiers() & (Qt::AltModifier | Qt::ShiftModifier)) == (Qt::AltModifier | Qt::ShiftModifier)) {
            e->accept();
            return true;
        }
        QTextCursor cursor = textCursor();
        if (QTextLayout *layout = cursor.block().layout()) {
            if (layout->lineForTextPosition(cursor.position() - cursor.block().position()).lineNumber() == 0) {
                handleHomeKey(e == QKeySequence::SelectStartOfLine);
                e->accept();
                return true;
            }
        }
    } else if (e == QKeySequence::DeleteStartOfWord && !textCursor().hasSelection()) {
        e->accept();
        QTextCursor c = textCursor();
        c.movePosition(QTextCursor::PreviousWord, QTextCursor::KeepAnchor);
        QString text = c.selectedText();
        int trail = trailingWhitespaces(text);
        if ( trail >= 1 ) {
            c = textCursor();
            c.movePosition(QTextCursor::PreviousCharacter,QTextCursor::KeepAnchor,trail);
        }
        c.removeSelectedText();
        return true;
    } else if (e == QKeySequence::DeleteEndOfWord && !textCursor().hasSelection()) {
        e->accept();
        QTextCursor c = textCursor();
        c.movePosition(QTextCursor::NextWord, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        return true;
    } else {
        switch (e->key()) {
        case Qt::Key_Tab:
        case Qt::Key_Backtab: {
            QTextCursor cursor = textCursor();
            indentText(cursor, e->key() == Qt::Key_Tab);
            e->accept();
            return true;
        }
        case Qt::Key_Backspace: {
            QTextCursor cursor = this->textCursor();
            if ((e->modifiers() & (Qt::ControlModifier
                                   | Qt::ShiftModifier
                                   | Qt::AltModifier
                                   | Qt::MetaModifier)) == Qt::NoModifier
                && !cursor.hasSelection()) {

                int pos = cursor.position();
                if (pos >= 1) {
                    QTextDocument *doc = cursor.document();
                    const QChar lookAhead = doc->characterAt(pos-1);
                    if (lookAhead == ' ') {
                        this->indentText(cursor,false);
                        e->accept();
                        return true;
                    }
                }
                if (this->autoBackspace(cursor)) {
                    this->setTextCursor(cursor);
                    e->accept();
                    return true;
                }
            }
            break;
        }
        case Qt::Key_Up:
        case Qt::Key_Down:
            if ((e->modifiers() & Qt::ControlModifier) && (e->modifiers()&Qt::ShiftModifier)) {
                this->moveLineUpDown(e->key() == Qt::Key_Up);
                return true;
            }
            if (e->modifiers() & Qt::ControlModifier) {
                verticalScrollBar()->triggerAction(
                        e->key() == Qt::Key_Up ? QAbstractSlider::SliderSingleStepSub :
                                                 QAbstractSlider::SliderSingleStepAdd);
                e->accept();
                return true;
            }
        case Qt::Key_Right:
        case Qt::Key_Left:
#ifdef Q_OS_MAC
            break;
#endif
            if ((e->modifiers()
                 & (Qt::AltModifier | Qt::ShiftModifier)) == (Qt::AltModifier | Qt::ShiftModifier)) {
                int diff_row = 0;
                int diff_col = 0;
                if (e->key() == Qt::Key_Up)
                    diff_row = -1;
                else if (e->key() == Qt::Key_Down)
                    diff_row = 1;
                else if (e->key() == Qt::Key_Left)
                    diff_col = -1;
                else if (e->key() == Qt::Key_Right)
                    diff_col = 1;
                handleBlockSelection(diff_row, diff_col);
                e->accept();
                return true;
            } else {
                // leave block selection mode
                if (m_inBlockSelectionMode) {
                    m_inBlockSelectionMode = false;
                    m_blockSelection.clear();
                    viewport()->update();
                }
            }
            break;
        case Qt::Key_PageUp:
        case Qt::Key_PageDown:
            if (e->modifiers() == Qt::ControlModifier) {
                verticalScrollBar()->triggerAction(
                        e->key() == Qt::Key_PageUp ? QAbstractSlider::SliderPageStepSub :
                                                     QAbstractSlider::SliderPageStepAdd);
                e->accept();
                return true;
            }
            break;
        default:
            break;
        }
    }
    return false;
}

bool LiteEditorWidgetBase::handleQuoteKey(QKeyEvent *e)
{
    if (((e->modifiers() & (Qt::ControlModifier|Qt::AltModifier)) != Qt::ControlModifier) &&
            m_textLexer->isLangSupport() && m_textLexer->isEndOfString(this->textCursor())) {
        QString keyText = e->text();
        // keyText == "\"" || keyText == "\'" || keyText == "`")
        if (m_textLexer->stringQuoteList().contains(keyText)) {
            QTextCursor cursor = textCursor();
            if (m_textLexer->hasStringBackslash()) {
                int pos = cursor.position();
                if (pos > 0) {
                    QChar ch = document()->characterAt(pos-1);
                    if (ch == '\\') {
                        QPlainTextEdit::keyPressEvent(e);
                        return true;
                    }
                }
            }
            if (!cursor.atBlockEnd()) {
                QString text = cursor.block().text();
                if (text.mid(cursor.positionInBlock(),1) == keyText) {
                    if (this->checkIsMatchBraces(cursor,keyText)) {
                        cursor.movePosition(QTextCursor::Right);
                        setTextCursor(cursor);
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

bool LiteEditorWidgetBase::handleBracketKey(QKeyEvent *e)
{
    if (((e->modifiers() & (Qt::ControlModifier|Qt::AltModifier)) != Qt::ControlModifier) &&
            (m_bLastBraces ||m_textLexer->isCanAutoCompleter(this->textCursor())) ) {

        if (m_bLastBraces) {
            if (e->text() == m_lastBraceText) {
                QTextCursor cursor = textCursor();
                cursor.movePosition(QTextCursor::Right,QTextCursor::MoveAnchor);
                setTextCursor(cursor);
                m_bLastBraces = false;
                return true;
            }
        }

        if (textCursor().hasSelection()) {
            QPlainTextEdit::keyPressEvent(e);
            return true;
        }

        m_bLastBraces = false;
        QString keyText = e->text();
        QString mr;
        if (m_autoBraces0 && keyText == "{") {
            mr = "}";
        } else if (m_autoBraces1 && keyText == "(") {
            mr = ")";
        } else if (m_autoBraces2 && keyText == "[") {
            mr = "]";
        } else if (m_autoBraces3 && keyText == "\'") {
            mr = "\'";
        } else if (m_autoBraces4 && keyText == "\"") {
            mr = "\"";
        } else if (m_autoBraces5 && keyText == "`") {
            if (m_mimeType == "text/x-gosrc") {
                mr = "`";
            }
        }

        if (m_textLexer->isInStringOrComment(this->textCursor())) {
            QPlainTextEdit::keyPressEvent(e);
            return true;
        }

        if (m_textLexer->stringQuoteList().contains(mr) && m_textLexer->hasStringBackslash()) {
            QTextCursor cursor = textCursor();
            int pos = cursor.position();
            if (pos > 0) {
                QChar ch = document()->characterAt(pos-1);
                if (ch == '\\') {
                    QPlainTextEdit::keyPressEvent(e);
                    return true;
                }
            }
        }

        if (keyText == ")" || keyText == "]" || keyText == "}") {
            QTextCursor cursor = textCursor();
            if (!cursor.atBlockEnd()) {
                QString text = cursor.block().text();
                if (text.mid(cursor.positionInBlock(),1) == keyText) {
                    if (this->checkIsMatchBraces(cursor,keyText)) {
                        cursor.movePosition(QTextCursor::Right);
                        setTextCursor(cursor);
                        return true;
                    }
                }
            }
        } else if (keyText == "(" || keyText == "[" || keyText == "{") {
            QTextCursor cursor = textCursor();
            if (!cursor.atBlockEnd()) {
                QString text = cursor.block().text();
                if (text.mid(cursor.positionInBlock(),1) == keyText) {
                    if (this->checkIsMatchBraces(cursor,keyText)) {
                        cursor.movePosition(QTextCursor::Right);
                        setTextCursor(cursor);
                        return true;
                    }
                } else if (text.at(cursor.positionInBlock()).isLetterOrNumber()) {
                     QPlainTextEdit::keyPressEvent(e);
                     return true;
                }
            }
        } else if (keyText == "\"" || keyText == "\'" || keyText == "`") {
            QTextCursor cursor = textCursor();
            if (!cursor.atBlockEnd()) {
                QString text = cursor.block().text();
                if (text.mid(cursor.positionInBlock(),1) == keyText) {
                    if (this->checkIsMatchBraces(cursor,keyText)) {
                        cursor.movePosition(QTextCursor::Right);
                        setTextCursor(cursor);
                        return true;
                    }
                } else {
                    int pos = cursor.positionInBlock();
                    if (text.at(pos).isLetterOrNumber()) {
                        QPlainTextEdit::keyPressEvent(e);
                        return true;
                    }
                    if (pos > 0) {
                        if (text.at(pos-1).isLetterOrNumber()) {
                            QPlainTextEdit::keyPressEvent(e);
                            return true;
                        }
                    }
                }
            }
        }
        if (!mr.isNull()) {
            QTextCursor cursor = textCursor();
            if (this->checkIsMatchBraces(cursor,keyText)) {
                cursor.beginEditBlock();
                int pos = cursor.position();
                if (cursor.hasSelection()) {
                    pos = cursor.selectionStart();
                }
                cursor.insertText(keyText+mr);
                cursor.setPosition(pos+1);
                cursor.endEditBlock();
                setTextCursor(cursor);
                m_bLastBraces = true;
                m_lastBraceText = mr;
                return true;
            }
        }
    }
    return false;
}

void LiteEditorWidgetBase::keyReleaseEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Control) {
        clearLink();
    }
    QPlainTextEdit::keyReleaseEvent(e);
}
