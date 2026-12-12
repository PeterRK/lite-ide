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
// Module: liteeditorwidgetbase.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "liteeditorwidgetbase.h"
#include "qtc_texteditor/basetextdocumentlayout.h"
#include "quickopenapi/quickopenapi.h"
#include <QCoreApplication>
#include <QApplication>
#include <QTextBlock>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QDebug>
#include <QMessageBox>
#include <QToolTip>
#include <QTextCursor>
#include <QTextDocumentFragment>
#include <QScrollBar>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QRegularExpression>
#include <QTimer>
#include <algorithm>
#include <cmath>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

const int PRIORITYLIST_LENGTH = 7;
const LiteApi::EditorNaviagteType MARKTYPE_PRIORITYLIST[PRIORITYLIST_LENGTH] = {
        LiteApi::EditorNavigateError, LiteApi::EditorNavigateBad, LiteApi::EditorNavigateWarning, LiteApi::EditorNavigateReload, LiteApi::EditorNavigateFind, LiteApi::EditorNavigateSelection, LiteApi::EditorNavigateNormal
    };

inline QColor markTypeColor(LiteApi::EditorNaviagteType type) {
    switch(type) {
    case LiteApi::EditorNavigateBad:
    case LiteApi::EditorNavigateError:
        return Qt::darkRed;
    case LiteApi::EditorNavigateWarning:
        //Returns orange color
        return QColor::fromRgb(255, 125, 0);
    case LiteApi::EditorNavigateNormal:
        return Qt::darkGreen;
    case LiteApi::EditorNavigateReload:
        return Qt::darkBlue;
    case LiteApi::EditorNavigateFind:
        return Qt::darkYellow;
    case LiteApi::EditorNavigateSelection:
        return Qt::darkBlue;
    }
    return Qt::darkGreen;
}

struct NavigateMark
{
    NavigateMark() {}
    ~NavigateMark()
    {
        foreach (Node *node, m_nodeList) {
            delete node;
        }
        m_nodeList.clear();
    }    

    struct Node {
        LiteApi::EditorNaviagteType type;
        QString msg;
        QString tag;
        int offset;
        int selection;

        QColor markColor() {
            return markTypeColor(type);
        }
    };
    void addNode(LiteApi::EditorNaviagteType type, const QString & msg, const QString &tag = "", int offset = 0, int selection = 0)
    {
        Node *node = new Node;
        node->type = type;
        node->msg = msg;
        node->offset = offset;
        node->selection = selection;
        node->tag = QString(tag);
        m_nodeList.append(node);
    }
    Node* findNode(LiteApi::EditorNaviagteType type)
    {
        foreach (Node *node, m_nodeList) {
            if (node->type == type) {
                return node;
            }
        }
        return 0;
    }
    void removeNode(LiteApi::EditorNaviagteType types, const QString &tag = "")
    {
        QMutableListIterator<Node*> i(m_nodeList);
        while (i.hasNext()) {
            Node *node = i.next();
            if ((node->type&types) && (tag.isEmpty() || tag == node->tag)) {
                i.remove();
                delete node;
            }
        }
    }
    bool isEmpty() const {
        return m_nodeList.isEmpty();
    }

    QList<Node*> m_nodeList;
};

typedef QMap<int,NavigateMark*> NavigateMarkMap;

class NavigateManager : public QObject
{
public:
    NavigateManager(QObject *parent) : QObject(parent)
    {
        m_type = LiteApi::EditorNavigateNormal;
    }
    ~NavigateManager()
    {
        clearAll();
    }
    void insertMark(int blockNumber, const QString &msg, LiteApi::EditorNaviagteType type, const QString &tag = "", int offset = 0, int selection = 0)
    {
         NavigateMarkMap::iterator it = markMap.find(blockNumber);
         if (it == markMap.end()) {
             NavigateMark *mark = new NavigateMark;
             mark->addNode(type, msg, tag, offset, selection);
             markMap.insert(blockNumber,mark);
         } else {
             NavigateMark *mark = it.value();
             NavigateMark::Node *node = mark->findNode(type);
             if (node) {
                 node->msg = msg;
                 node->tag = tag;
                 node->offset = offset;
                 node->selection = selection;
             } else {
                 mark->addNode(type,msg,tag,offset,selection);
             }
         }
    }
    void clearAllNavigateMark(LiteApi::EditorNaviagteType types, const QString &tag = "")
    {
        QMutableMapIterator<int,NavigateMark*> i(markMap);
        while (i.hasNext()) {
            i.next();
            NavigateMark *mark = i.value();
            mark->removeNode(types, tag);
            if (mark->isEmpty()) {
                delete mark;
                i.remove();
            }
        }
    }
    void clearAll()
    {
        foreach(NavigateMark *mark,markMap.values()) {
            delete mark;
        }
        markMap.clear();
    }
    void setType(LiteApi::EditorNaviagteType type, const QString &msg)
    {
        m_type = type;
        m_msg = msg;
    }
    QColor headMarkColor()
    {
        return markTypeColor(m_type);
    }
public:
    NavigateMarkMap markMap;
    LiteApi::EditorNaviagteType m_type;
    QString m_msg;
};

class TextEditExtraArea : public QWidget {
public:
    TextEditExtraArea(LiteEditorWidgetBase *edit):QWidget(edit) {
        textEdit = edit;
        setAutoFillBackground(true);
    }
public:

    QSize sizeHint() const {
        return QSize(textEdit->extraAreaWidth(), 0);
    }
protected:
    void paintEvent(QPaintEvent *event){
        textEdit->extraAreaPaintEvent(event);
    }
    void mousePressEvent(QMouseEvent *event){
        textEdit->extraAreaMouseEvent(event);
    }
    void mouseMoveEvent(QMouseEvent *event){
        textEdit->extraAreaMouseEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent *event){
        textEdit->extraAreaMouseEvent(event);
    }
    void leaveEvent(QEvent *event){
        textEdit->extraAreaLeaveEvent(event);
    }

    void wheelEvent(QWheelEvent *event) {
        QCoreApplication::sendEvent(textEdit->viewport(), event);
    }
protected:
    LiteEditorWidgetBase *textEdit;
};

class TextEditNavigateArea : public QWidget {
public:
    TextEditNavigateArea(LiteEditorWidgetBase *edit):QWidget(edit) {
        textEdit = edit;
        setAutoFillBackground(true);
    }
public:

    QSize sizeHint() const {
        return QSize(textEdit->navigateAreaWidth(), 0);
    }
protected:
    void paintEvent(QPaintEvent *event){
        textEdit->navigateAreaPaintEvent(event);
    }
    void mousePressEvent(QMouseEvent *event){
        textEdit->navigateAreaMouseEvent(event);
    }
    void mouseMoveEvent(QMouseEvent *event){
        textEdit->navigateAreaMouseEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent *event){
        textEdit->navigateAreaMouseEvent(event);
    }
    void enterEvent(QEvent * event) {
        this->setMouseTracking(true);
        textEdit->navigateAreaEnterEvent(event);
    }
    void leaveEvent(QEvent *event){
        this->setMouseTracking(false);
        textEdit->navigateAreaLeaveEvent(event);
    }
protected:
    LiteEditorWidgetBase *textEdit;
};

class BaseTextLexer : public LiteApi::ITextLexer
{
public:
    BaseTextLexer(QObject *parent = 0) : LiteApi::ITextLexer(parent),
        m_bAC(true), m_bCC(true)
    {
    }
    virtual bool isLangSupport() const {
        return false;
    }
    virtual bool isInComment(const QTextCursor &/*cursor*/) const {
        return false;
    }
    virtual bool isInString(const QTextCursor &cursor) const {
        int pos = cursor.positionInBlock();
        if (pos == 0) {
            return false;
        }
        QString text = cursor.block().text();
        if (text.mid(pos).indexOf("\"") < 0) {
            return false;
        }
        if (text.left(pos).indexOf("\"") < 0) {
            return false;
        }
        return true;
    }
    virtual bool isInEmptyString(const QTextCursor &cursor) const {
        int pos = cursor.positionInBlock();
        if (pos > 0) {
            QString text = cursor.block().text();
            return text.at(pos-1) == '\"' && text.at(pos) == '\"';
        }
        return false;
    }
    virtual bool isEndOfString(const QTextCursor &cursor) const {
        int pos = cursor.positionInBlock();
        return cursor.block().text().at(pos) == '\"';
    }
    virtual bool isInStringOrComment(const QTextCursor &cursor) const {
        if (isInString(cursor)) {
            return true;
        }
        return false;
    }
    virtual bool isInImport(const QTextCursor &/*cursor*/) const {
        return false;
    }
    virtual bool isCanAutoCompleter(const QTextCursor &/*cursor*/) const {
        return m_bAC;
    }
    virtual void setCanCodeCompleter(bool b) {
        m_bCC = b;
    }
    virtual void setCanAutoCompleter(bool b) {
        m_bAC = b;
    }
    virtual int startOfFunctionCall(const QTextCursor &/*cursor*/) const {
        return -1;
    }
    virtual QString fetchFunctionTip(const QString &/*func*/, const QString &/*kind*/, const QString &/*info*/)
    {
        return QString();
    }
    virtual bool fetchFunctionArgs(const QString &/*str*/, int &/*argnr*/, int &/*parcount*/)
    {
        return false;
    }
    virtual QString stringQuoteList() const
    {
        return QString("\"");
    }
    virtual bool hasStringBackslash() const
    {
        return false;
    }
protected:
    bool m_bAC;
    bool m_bCC;
};

LiteEditorWidgetBase::LiteEditorWidgetBase(LiteApi::IApplication *app, QWidget *parent)
    : QPlainTextEdit(parent),
      m_liteApp(app),
      m_editorMark(0),
      m_textLexer(new BaseTextLexer()),
      m_contentsChanged(false),
      m_lastCursorChangeWasInteresting(false)
{
    m_inputCursorOffset = 0;
    m_upToolTipTime = 200;
    m_linkPressed = false;
    m_moveLineUndoHack = false;
    setLineWrapMode(QPlainTextEdit::NoWrap);
    m_extraArea = new TextEditExtraArea(this);
    m_navigateArea = new TextEditNavigateArea(this);
    m_navigateManager = new NavigateManager(this);

    m_indentLineForeground = QColor(Qt::darkCyan);
    m_visualizeWhitespaceForeground = QColor(Qt::darkGray);
    m_extraForeground = QColor(Qt::darkCyan);
    m_extraBackground = m_extraArea->palette().color(QPalette::Window);
    m_currentLineBackground = QColor(180,200,200,128);
    m_matchBracketsBackground = QColor(Qt::gray);
    m_matchBracketsBackground.setAlpha(128);

    setLayoutDirection(Qt::LeftToRight);
    viewport()->setMouseTracking(true);

    m_allowVscrollLastLine = true;
    m_lineNumbersVisible = true;
    m_navigateWidgetVisible = true;
    m_marksVisible = true;
    m_codeFoldingVisible = true;
    m_rightLineVisible = true;
    m_eofVisible = false;
    m_indentLineVisible = true;
    m_rightLineWidth = 80;
    m_lastSaveRevision = 0;
    m_extraAreaSelectionNumber = -1;
    m_autoIndent = true;
    m_bLastBraces = false;
    m_bTabUseSpace = false;
    m_nTabSize = 4;
    m_mouseOnFoldedMarker = false;
    m_uplinkSkip = false;
    m_mouseNavigation = true;
    m_showLinkNavigation = false;
    m_showLinkInfomation = false;
    m_visualizeWhitespace = false;
    m_lastLine = -1;
    m_inBlockSelectionMode = false;
    m_maxTipInfoLines = 10;

    m_upToolTipDeployTimer = new QTimer(this);
    m_upToolTipDeployTimer->setSingleShot(true);
    connect(m_upToolTipDeployTimer,SIGNAL(timeout()),this,SLOT(uplinkDeployTimeout()));
    m_upToolTipTimer = new QTimer(this);
    m_upToolTipTimer->setSingleShot(true);
    connect(m_upToolTipTimer,SIGNAL(timeout()),this,SLOT(uplinkInfoTimeout()));

    m_searchMarkTimer.setSingleShot(true);
    connect(&m_searchMarkTimer, &QTimer::timeout, this, &LiteEditorWidgetBase::updateSearchMarks);

    connect(this, SIGNAL(blockCountChanged(int)), this, SLOT(slotUpdateExtraAreaWidth()));
    connect(this, SIGNAL(modificationChanged(bool)), this, SLOT(slotModificationChanged(bool)));
    connect(this, SIGNAL(cursorPositionChanged()), this, SLOT(slotCursorPositionChanged()));
    //connect(this, SIGNAL(selectionChanged()),this,SLOT(updateSelection()));
    connect(this, SIGNAL(updateRequest(QRect, int)), this, SLOT(slotUpdateRequest(QRect, int)));
    connect(this->document(),SIGNAL(contentsChange(int,int,int)),this,SLOT(editContentsChanged(int,int,int)));
    connect(this,SIGNAL(selectionChanged()),this,SLOT(slotSelectionChanged()));
    connect(this->verticalScrollBar(),SIGNAL(rangeChanged(int,int)),this,SLOT(verticalScrollBarRangeChanged(int,int)));

    QTextDocument *doc = this->document();
    if (doc) {
        TextEditor::BaseTextDocumentLayout *layout = new TextEditor::BaseTextDocumentLayout(doc);
        layout->m_tabSettings.m_autoIndent = true;
        layout->m_tabSettings.m_autoSpacesForTabs = m_bTabUseSpace;
        layout->m_tabSettings.m_tabSize = m_nTabSize;
        doc->setDocumentLayout(layout);
        connect(layout,SIGNAL(updateBlock(QTextBlock)),this,SLOT(updateBlock(QTextBlock)));
        connect(layout,SIGNAL(documentSizeChanged(QSizeF)),this,SLOT(documentSizeChanged(QSizeF)));
    }
    updateTabWidth();
}

LiteEditorWidgetBase::~LiteEditorWidgetBase()
{
}

void LiteEditorWidgetBase::setEditorMark(LiteApi::IEditorMark *mark)
{
    m_editorMark = mark;
    if (m_editorMark) {
        connect(m_editorMark,SIGNAL(markListChanged(int)),m_extraArea,SLOT(update()));
    }
}

void LiteEditorWidgetBase::setTextLexer(LiteApi::ITextLexer *lexer)
{
    m_textLexer.reset(lexer);
}

void LiteEditorWidgetBase::setTabSize(int n)
{
    m_nTabSize = n;
    updateTabWidth();
    TextEditor::BaseTextDocumentLayout *layout = (TextEditor::BaseTextDocumentLayout*)document()->documentLayout();
    if (layout) {
        layout->m_tabSettings.m_tabSize = m_nTabSize;
    }
}

int LiteEditorWidgetBase::tabSize() const
{
    return m_nTabSize;
}

void LiteEditorWidgetBase::updateTabWidth()
{
    setTabStopDistance(QFontMetrics(font()).averageCharWidth() * m_nTabSize);
}

void LiteEditorWidgetBase::setTabToSpaces(bool b)
{
    m_bTabUseSpace = b;
    TextEditor::BaseTextDocumentLayout *layout = (TextEditor::BaseTextDocumentLayout*)document()->documentLayout();
    if (layout) {
        layout->m_tabSettings.m_autoSpacesForTabs = m_bTabUseSpace;
    }
}

void LiteEditorWidgetBase::initLoadDocument()
{
    m_lastSaveRevision = document()->revision();
    document()->setModified(false);
    this->moveCursor(QTextCursor::Start);
}


void LiteEditorWidgetBase::editContentsChanged(int position, int charsRemoved, int charsAdded)
{
    m_contentsChanged = true;
    QTextDocument *doc = this->document();
    TextEditor::BaseTextDocumentLayout *documentLayout = static_cast<TextEditor::BaseTextDocumentLayout*>(doc->documentLayout());
    const QTextBlock posBlock = doc->findBlock(position);

    // Keep the line numbers and the block information for the text marks updated
    if (charsRemoved != 0) {
        documentLayout->updateMarksLineNumber();
        documentLayout->updateMarksBlock(posBlock);
    } else {
        const QTextBlock nextBlock = doc->findBlock(position + charsAdded);
        if (posBlock != nextBlock) {
            documentLayout->updateMarksLineNumber();
            documentLayout->updateMarksBlock(posBlock);
            documentLayout->updateMarksBlock(nextBlock);
        } else {
            documentLayout->updateMarksBlock(posBlock);
        }
    }
    if (!m_findExpression.pattern().isEmpty() || !m_selectionExpression.pattern().isEmpty()) {
        scheduleSearchMarks();
    }
}

struct MatchBracePos {
    int startPos;
    int matchPos;
    bool startIsLeft;
    bool startIsOpen;
    TextEditor::TextBlockUserData::MatchType matchType;
};

static bool findMatchBrace(QTextCursor &cur, MatchBracePos &mb)
{
    QTextBlock block = cur.block();
    int pos = cur.positionInBlock();
    mb.startPos = -1;
    mb.matchPos = -1;
    if (block.isValid()) {
        TextEditor::TextBlockUserData *data = static_cast<TextEditor::TextBlockUserData*>(block.userData());
        if (data) {
            TextEditor::Parentheses ses = data->parentheses();
            QChar chr;
            int i = ses.size();
            while(i--) {
                TextEditor::Parenthesis s = ses.at(i);
                if (s.pos == pos || s.pos+1 == pos) {
                    mb.startPos = cur.block().position()+s.pos;
                    mb.startIsLeft = (s.pos == pos);
                    mb.startIsOpen = (s.type == TextEditor::Parenthesis::Opened);
                    chr = s.chr;
                    break;
                }
            }
            if (mb.startPos != -1) {
                if (mb.startIsOpen) {
                    cur.setPosition(mb.startPos);
                    mb.matchType = TextEditor::TextBlockUserData::checkOpenParenthesis(&cur,chr);
                    mb.matchPos = cur.position()-1;
                } else {
                    cur.setPosition(mb.startPos+1);
                    mb.matchType = TextEditor::TextBlockUserData::checkClosedParenthesis(&cur,chr);
                    mb.matchPos = cur.position();
                }
                return true;
            }
        }
    }
    return false;
}

void LiteEditorWidgetBase::gotoMatchBrace()
{
    QTextCursor cur = this->textCursor();
    MatchBracePos mb;
    if (findMatchBrace(cur,mb) && mb.matchType == TextEditor::TextBlockUserData::Match) {
        if (mb.startIsLeft) {
            cur.setPosition(mb.matchPos+1);
        } else {
            cur.setPosition(mb.matchPos);
        }
        this->setTextCursor(cur);
        if (!cur.block().isVisible()) {
            unfold();
        }
        ensureCursorVisible();
    }
}

void LiteEditorWidgetBase::highlightCurrentLine()
{    
    QTextCursor cur = textCursor();
    if (!cur.block().isVisible()) {
        unfold();
    }

//    if (!isReadOnly()) {
//        QTextEdit::ExtraSelection full;
//        full.format.setBackground(m_currentLineBackground);
//        full.format.setProperty(QTextFormat::FullWidthSelection, true);
//        full.cursor = this->textCursor();
//        //full.cursor.select(QTextCursor::LineUnderCursor);
//        setExtraSelections(LiteApi::CurrentLineSelection,QList<QTextEdit::ExtraSelection>() << full );
//    }

    QList<QTextEdit::ExtraSelection> extraSelections;
    MatchBracePos mb;
    if (findMatchBrace(cur,mb)) {
        if (mb.matchType == TextEditor::TextBlockUserData::Match) {
            QTextEdit::ExtraSelection selection;
            cur.setPosition(mb.startPos);
            cur.movePosition(QTextCursor::Right,QTextCursor::KeepAnchor,1);
            selection.cursor = cur;
            selection.format.setFontUnderline(true);
            selection.format.setBackground(m_matchBracketsBackground);
            selection.format.setProperty(LiteEditorWidgetBase::MatchBrace,true);
            extraSelections.append(selection);

            cur.setPosition(mb.matchPos);
            cur.movePosition(QTextCursor::Right,QTextCursor::KeepAnchor,1);
            selection.cursor = cur;
            selection.format.setFontUnderline(true);
            selection.format.setProperty(LiteEditorWidgetBase::MatchBrace,true);
            extraSelections.append(selection);
        } else if (mb.matchType == TextEditor::TextBlockUserData::Mismatch) {
            QTextEdit::ExtraSelection selection;
            cur.setPosition(mb.startPos);
            cur.movePosition(QTextCursor::Right,QTextCursor::KeepAnchor,1);
            selection.cursor = cur;
            selection.format.setFontUnderline(true);
            selection.format.setUnderlineStyle(QTextCharFormat::SpellCheckUnderline);
            selection.format.setProperty(LiteEditorWidgetBase::MatchBrace,true);
            selection.format.setForeground(Qt::red);
            extraSelections.append(selection);
        }
    }
    setExtraSelections(LiteApi::ParenthesesMatchingSelection,extraSelections);
    viewport()->update();
}

static int foldBoxWidth(const QFontMetrics &fm)
{
    const int lineSpacing = fm.lineSpacing();
    return lineSpacing/2+lineSpacing%2+1;
}

QWidget* LiteEditorWidgetBase::extraArea()
{
    return m_extraArea;
}

QWidget *LiteEditorWidgetBase::navigateArea()
{
    return m_navigateArea;
}

void LiteEditorWidgetBase::setCurrentLineColor(const QColor &background)
{
    if (background.isValid()) {
        m_currentLineBackground = background;
    } else {
        m_currentLineBackground = QColor(180,200,200,128);
    }
    m_currentLineBackground.setAlpha(128);
}

void LiteEditorWidgetBase::setMatchBracketsColor(const QColor &background)
{
    if (background.isValid()) {
        m_matchBracketsBackground = background;
    } else {
        m_matchBracketsBackground = Qt::gray;
    }
    m_matchBracketsBackground.setAlpha(128);
}

void LiteEditorWidgetBase::setIndentLineColor(const QColor &foreground)
{
    if (foreground.isValid()) {
        m_indentLineForeground = foreground;
    } else {
        m_indentLineForeground = QColor(Qt::darkCyan);
    }
    m_indentLineForeground.setAlpha(128);
}

void LiteEditorWidgetBase::setVisualizeWhitespaceColor(const QColor &foreground)
{
    if (foreground.isValid()) {
        m_visualizeWhitespaceForeground = foreground;
    } else {
        m_visualizeWhitespaceForeground = QColor(Qt::darkGray);
    }
    m_visualizeWhitespaceForeground.setAlpha(200);
}

void LiteEditorWidgetBase::setExtraColor(const QColor &foreground,const QColor &background)
{
    if (foreground.isValid()) {
        m_extraForeground = foreground;
    } else {
        m_extraForeground = QColor(Qt::darkCyan);
    }
    if (background.isValid()) {
        m_extraBackground = background;
    } else {
        m_extraBackground = m_extraArea->palette().color(QPalette::Window);
    }
}

int LiteEditorWidgetBase::extraAreaWidth()
{
    int space = 0;
    const QFontMetrics fm(m_extraArea->fontMetrics());
    if (m_lineNumbersVisible) {
        QFont fnt = m_extraArea->font();
        fnt.setBold(true);
        const QFontMetrics linefm(fnt);
        int digits = 2;
        int max = qMax(1, blockCount());
        while (max >= 100) {
            max /= 10;
            ++digits;
        }
        space += linefm.horizontalAdvance(QLatin1Char('9')) * digits;
    }
    if (m_marksVisible) {
        int markWidth = fm.lineSpacing();
        space += markWidth;
    } else {
        space += 3;
    }
    if (m_codeFoldingVisible) {
        space += foldBoxWidth(fm);
    }
    space += 4;

    return space;
}

void LiteEditorWidgetBase::drawFoldingMarker(QPainter *painter, const QPalette&,
                                       const QRect &rect,
                                       bool expanded) const
{
    painter->save();
    painter->setPen(Qt::NoPen);
    int size = rect.size().width();
    int sqsize = 2*(size/2);

    QColor textColor = m_extraForeground;
    QColor brushColor = m_extraBackground;

    textColor.setAlpha(128);
    brushColor.setAlpha(128);
    QPolygon a;
    if (expanded) {
        // down arrow
        //a.setPoints(3, 0, sqsize/3,  sqsize/2, sqsize  - sqsize/3,  sqsize, sqsize/3);
        a.setPoints(3, 1, sqsize/2+sqsize/3,  sqsize/2+sqsize/3, sqsize/2+sqsize/3,sqsize/2+sqsize/3,1);
    } else {
        // right arrow
        a.setPoints(3, sqsize - sqsize/3, sqsize/2,  sqsize/2 - sqsize/3, 0,  sqsize/2 - sqsize/3, sqsize);
    }
    painter->translate(0.5, 0.5);
    painter->setRenderHint(QPainter::Antialiasing);
    painter->translate(rect.topLeft());
    painter->setPen(textColor);
    if (expanded) {
        painter->setBrush(textColor);
    } else {
        painter->setBrush(brushColor);
    }
    painter->drawPolygon(a);
    painter->restore();

}

void LiteEditorWidgetBase::extraAreaPaintEvent(QPaintEvent *e)
{
    QTextDocument *doc = document();

    int selStart = textCursor().selectionStart();
    int selEnd = textCursor().selectionEnd();

    QPalette pal = m_extraArea->palette();
    pal.setCurrentColorGroup(QPalette::Active);
    QPainter painter(m_extraArea);
    const QFontMetrics fm(m_extraArea->font());

    int fmLineSpacing = fm.lineSpacing();
    int markWidth = 0;
    if (m_marksVisible)
        markWidth += fm.lineSpacing();

    const int collapseColumnWidth = m_codeFoldingVisible ? foldBoxWidth(fm): 0;
    const int extraAreaWidth = m_extraArea->width() - collapseColumnWidth;

//    painter.fillRect(e->rect(), pal.color(QPalette::Base));
//    painter.fillRect(e->rect().intersected(QRect(0, 0, m_extraArea->width(), INT_MAX)),
//                     m_extraBackground);
    painter.fillRect(e->rect(),m_extraBackground);
    //painter.setPen(QPen(m_extraForeground,1,Qt::DotLine));
   // painter.drawLine(extraAreaWidth - 3, e->rect().top(), extraAreaWidth - 3, e->rect().bottom());
    //painter.drawLine(e->rect().width()-1, e->rect().top(), e->rect().width()-1, e->rect().bottom());

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    qreal top = blockBoundingGeometry(block).translated(contentOffset()).top();
    qreal bottom = top;

    painter.setPen(QPen(m_extraForeground,1));
    while (block.isValid() && top <= e->rect().bottom()) {

        top = bottom;
        const qreal height = blockBoundingRect(block).height();
        bottom = top + height;
        QTextBlock nextBlock = block.next();

        QTextBlock nextVisibleBlock = nextBlock;
        int nextVisibleBlockNumber = blockNumber + 1;

        if (!nextVisibleBlock.isVisible()) {
            // invisible blocks do have zero line count
            nextVisibleBlock = doc->findBlockByLineNumber(nextVisibleBlock.firstLineNumber());
            nextVisibleBlockNumber = nextVisibleBlock.blockNumber();
        }

        if (bottom < e->rect().top()) {
            block = nextVisibleBlock;
            blockNumber = nextVisibleBlockNumber;
            continue;
        }

        if (m_codeFoldingVisible || m_marksVisible) {
            painter.save();
            painter.setRenderHint(QPainter::Antialiasing, false);

            int previousBraceDepth = block.previous().userState();
            if (previousBraceDepth >= 0)
                previousBraceDepth >>= 8;
            else
                previousBraceDepth = 0;

            int braceDepth = block.userState();
            if (!nextBlock.isVisible()) {
                QTextBlock lastInvisibleBlock = nextVisibleBlock.previous();
                if (!lastInvisibleBlock.isValid())
                    lastInvisibleBlock = doc->lastBlock();
                braceDepth = lastInvisibleBlock.userState();
            }
            if (braceDepth >= 0)
                braceDepth >>= 8;
            else
                braceDepth = 0;

            if (TextEditor::TextBlockUserData *userData = static_cast<TextEditor::TextBlockUserData*>(block.userData())) {
                if (m_marksVisible) {
                    int xoffset = 2;
                    foreach (TextEditor::ITextMark *mrk, userData->marks()) {
                        int radius = fmLineSpacing - 1;
                        QRect r(xoffset*mrk->indexOfType(), top, radius, radius);
                        mrk->paint(&painter, r);
                    }
                }
            }

            if (m_codeFoldingVisible) {
                TextEditor::TextBlockUserData *nextBlockUserData = TextEditor::BaseTextDocumentLayout::testUserData(nextBlock);

                bool drawBox = nextBlockUserData
                               && TextEditor::BaseTextDocumentLayout::foldingIndent(block) < nextBlockUserData->foldingIndent();

                int boxWidth = foldBoxWidth(fm)+1;
                if (drawBox) {
                    bool expanded = nextBlock.isVisible();
                    QRect box(extraAreaWidth-2, top + (fm.lineSpacing()-boxWidth)/2,
                              boxWidth-1,boxWidth-1);
                    drawFoldingMarker(&painter, pal, box, expanded);
                }
            }

            painter.restore();
        }

        if (block.revision() != m_lastSaveRevision) {
            painter.save();
            painter.setRenderHint(QPainter::Antialiasing, false);
            if (block.revision() < 0)
                painter.setPen(QPen(Qt::darkGreen, 2));
            else
                painter.setPen(QPen(Qt::red, 2));
            painter.drawLine(extraAreaWidth - 1, top, extraAreaWidth - 1, bottom - 1);
            painter.restore();
        }


//        if (/*m_marksVisible &&*/ m_editorMark) {
//            m_editorMark->paint(&painter,blockNumber,0,top,fmLineSpacing-0.5,fmLineSpacing-1);
//        }
        if (m_lineNumbersVisible) {

            painter.setPen(QPen(m_extraForeground,2));//pal.color(QPalette::BrightText));
            //int indent = TextEditor::BaseTextDocumentLayout::foldingIndent(block);
            const QString &number = QString::number(blockNumber + 1);
            //const QString &number2 = QString::number(indent);
            bool selected = (
                    (selStart < block.position() + block.length()
                    && selEnd > block.position())
                    || (selStart == selEnd && selStart == block.position())
                    );            
            if (selected) {
                painter.save();
                QFont f = painter.font();
                f.setBold(true);
                painter.setFont(f);
                //painter.setPen(QPen(Qt::black,2));
            }
            painter.drawText(QRectF(markWidth, top, extraAreaWidth - markWidth - 4, height), Qt::AlignRight, number);
            if (selected)
                painter.restore();
            painter.setPen(QPen(m_extraForeground,1));//pal.color(QPalette::BrightText));
        }
        block = nextVisibleBlock;
        blockNumber = nextVisibleBlockNumber;
    }

}

void LiteEditorWidgetBase::extraAreaMouseEvent(QMouseEvent *e)
{
    QTextCursor cursor = cursorForPosition(QPoint(0, e->pos().y()));
    if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonDblClick) {
        if (e->button() == Qt::LeftButton) {
            int boxWidth = foldBoxWidth(fontMetrics());
            QTextBlock block = cursor.block();
            bool canFold = TextEditor::BaseTextDocumentLayout::canFold(block);
            if (m_codeFoldingVisible && canFold && e->pos().x() >= extraAreaWidth() - boxWidth-4) {
                if (!cursor.block().next().isVisible()) {
                    toggleBlockVisible(cursor.block());
                    //moveCursorVisible(false);
                } else {
                    QTextBlock c = cursor.block();
                    toggleBlockVisible(c);
                    moveCursorVisible(false);
                }
            } else {
                QTextCursor selection = cursor;
                selection.setVisualNavigation(true);
                m_extraAreaSelectionNumber = selection.blockNumber();
                selection.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                selection.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
                setTextCursor(selection);
            }
        }
    } else if (m_extraAreaSelectionNumber >= 0) {
        QTextCursor selection = cursor;
        selection.setVisualNavigation(true);
        if (e->type() == QEvent::MouseMove) {
            QTextBlock anchorBlock = document()->findBlockByNumber(m_extraAreaSelectionNumber);
            selection.setPosition(anchorBlock.position());
            if (cursor.blockNumber() < m_extraAreaSelectionNumber) {
                selection.movePosition(QTextCursor::EndOfBlock);
                selection.movePosition(QTextCursor::Right);
            }
            selection.setPosition(cursor.block().position(), QTextCursor::KeepAnchor);
            if (cursor.blockNumber() >= m_extraAreaSelectionNumber) {
                selection.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                selection.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            }
        } else {
            m_extraAreaSelectionNumber = -1;
            return;
        }
        setTextCursor(selection);
    }
}

void LiteEditorWidgetBase::extraAreaLeaveEvent(QEvent *)
{

}

int LiteEditorWidgetBase::navigateAreaWidth()
{
    return 16;
#ifdef Q_OS_MAC
    return qApp->style()->pixelMetric(QStyle::PM_ScrollBarExtent);
#else
    return 16;
#endif
}

void LiteEditorWidgetBase::navigateAreaPaintEvent(QPaintEvent *e)
{
    QPalette pal = m_navigateArea->palette();
    pal.setCurrentColorGroup(QPalette::Active);
    QPainter painter(m_navigateArea);

    //painter.fillRect(e->rect(), pal.color(QPalette::Base));
    //painter.fillRect(e->rect().intersected(QRect(0, 0, m_navigateArea->width(), m_navigateArea->height())),
    //                 m_extraBackground);
    painter.fillRect(e->rect(),m_extraBackground);

    int width = this->navigateAreaWidth();
    painter.fillRect(2,2,width-4,width-4,m_navigateManager->headMarkColor());
    int count = this->blockCount();
    int height = this->viewport()->rect().height()-2*m_navigateArea->width();
    QMapIterator<int,NavigateMark*> i(m_navigateManager->markMap);
    while(i.hasNext()) {
        i.next();
        if (!i.value()->isEmpty()) {
            int pos = i.key()*height*1.0/count;
            //QColor markColor;
            NavigateMark::Node *node;
            const LiteApi::EditorNaviagteType * pList = MARKTYPE_PRIORITYLIST;
            for (int j=0; j<PRIORITYLIST_LENGTH; j++) {
                node = i.value()->findNode(pList[j]);
                if (node) {
                    painter.fillRect(2,width+pos,width-4,4,node->markColor());
                    break;
                }
            }
        }
    }
}

NavigateMark* LiteEditorWidgetBase::findNavigateMarkByPos(const QPoint &pos, int *poffset, int *pLine)
{
    int count = this->blockCount();
    int height = this->viewport()->rect().height()-2*m_navigateArea->width();
    int width = m_navigateArea->width();
    QMapIterator<int,NavigateMark*> i(m_navigateManager->markMap);
    while(i.hasNext()) {
        i.next();
        if (!i.value()->isEmpty()) {
            int offset = i.key()*height*1.0/count;
            QRect rect(0,width+offset-1,width,4+1);
            if (rect.contains(pos)) {
                if (poffset) {
                    *poffset = offset+width;
                }
                if (pLine) {
                    *pLine = i.key();
                }
                return i.value();
            }
        }
    }
    return 0;
}


int LiteEditorWidgetBase::isInNavigateMark(const QPoint &pos, int *poffset)
{
    int count = this->blockCount();
    int height = this->viewport()->rect().height()-2*m_navigateArea->width();
    int width = m_navigateArea->width();
    QMapIterator<int,NavigateMark*> i(m_navigateManager->markMap);
    while(i.hasNext()) {
        i.next();
        if (!i.value()->isEmpty()) {
            int offset = i.key()*height*1.0/count;
            QRect rect(0,width+offset-1,width,4+1);
            if (rect.contains(pos)) {
                if (poffset) {
                    *poffset = offset+width;
                }
                return i.key();
            }
        }
    }
    return -1;
}

bool LiteEditorWidgetBase::isInNavigateHead(const QPoint &pos)
{
    int width = m_navigateArea->width();
    QRect rect(0,0,width,width);
    if (rect.contains(pos)) {
        return true;
    }
    return false;
}

static NavigateMark::Node *findMarkPriorityNode(NavigateMark *mark)
{
    const LiteApi::EditorNaviagteType * pList = MARKTYPE_PRIORITYLIST;
    for (int j=0; j<PRIORITYLIST_LENGTH; j++) {
        NavigateMark::Node *node = mark->findNode(pList[j]);
        if (node) {
            return node;
        }
    }
    return 0;
}

void LiteEditorWidgetBase::navigateAreaMouseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton &&
        (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonDblClick)) {
        int line = -1;
        NavigateMark *mark = findNavigateMarkByPos(e->pos(),0,&line);
        if (mark) {
            NavigateMark::Node *node = findMarkPriorityNode(mark);
            if (node) {
                this->gotoLine(line,node->offset,true,node->selection);
            }
        }
    } else if (e->type() == QEvent::MouseMove) {
        bool tooltip = false;
        if (isInNavigateHead(e->pos())) {
            tooltip = true;
            QPoint pos(1,1);
            showTipText(m_navigateArea->mapToGlobal(pos),this->m_navigateManager->m_msg,this->m_navigateArea);
        } else {
            int offset = 0;
            NavigateMark *mark = findNavigateMarkByPos(e->pos(),&offset,0);
            if (mark) {
                NavigateMark::Node *node = findMarkPriorityNode(mark);
                if (node) {
                    tooltip = true;
                    QPoint pos(1,offset);
                    showTipText(m_navigateArea->mapToGlobal(pos),node->msg,this->m_navigateArea);
                }
            }
        }
        if (!tooltip) {
            hideTipText();
        }
    }
}

void LiteEditorWidgetBase::navigateAreaLeaveEvent(QEvent */*e*/)
{
}

void LiteEditorWidgetBase::navigateAreaEnterEvent(QEvent */*e*/)
{
}

void LiteEditorWidgetBase::resizeEvent(QResizeEvent *e)
{
    QPlainTextEdit::resizeEvent(e);
    QRect cr = contentsRect();
    m_extraArea->setGeometry(
                QStyle::visualRect(layoutDirection(), cr,
                                   QRect(cr.left(), cr.top(), extraAreaWidth(), cr.height())));
    m_navigateArea->setGeometry(
                QStyle::visualRect(layoutDirection(), cr,
                                   QRect(cr.left()+extraAreaWidth()+viewport()->rect().width(), cr.top(), navigateAreaWidth(), cr.height())));
    m_navigateArea->update();
}


void LiteEditorWidgetBase::slotUpdateExtraAreaWidth()
{
    if (isLeftToRight())
        setViewportMargins(extraAreaWidth(), 0, navigateAreaWidth(), 0);
    else
        setViewportMargins(navigateAreaWidth(), 0, extraAreaWidth(), 0);
}

void LiteEditorWidgetBase::slotModificationChanged(bool m)
{
    if (m)
        return;

    int oldLastSaveRevision = m_lastSaveRevision;
    m_lastSaveRevision = document()->revision();

    if (oldLastSaveRevision != m_lastSaveRevision) {
        QTextBlock block = document()->begin();
        while (block.isValid()) {
            if (block.revision() < 0 || block.revision() != oldLastSaveRevision) {
                block.setRevision(-m_lastSaveRevision - 1);
            } else {
                block.setRevision(m_lastSaveRevision);
            }
            block = block.next();
        }
    }
    m_extraArea->update();
}

void LiteEditorWidgetBase::slotUpdateRequest(const QRect &r, int dy)
{
    if (dy)
        m_extraArea->scroll(0, dy);
    else if (r.width() > 4) { // wider than cursor width, not just cursor blinking
        m_extraArea->update(0, r.y(), m_extraArea->width(), r.height());
        //if (!d->m_searchExpr.isEmpty()) {
        //    const int m = d->m_searchResultOverlay->dropShadowWidth();
        //    viewport()->update(r.adjusted(-m, -m, m, m));
        //}
    }
    if (r.contains(viewport()->rect()))
        slotUpdateExtraAreaWidth();
}

static bool convertPosition(const QTextDocument *document, int pos, int *line, int *column)
{
    QTextBlock block = document->findBlock(pos);
    if (!block.isValid()) {
        (*line) = -1;
        (*column) = -1;
        return false;
    } else {
        (*line) = block.blockNumber() + 1;
        (*column) = pos - block.position();
        return true;
    }
}

QByteArray LiteEditorWidgetBase::saveState() const
{
    QByteArray state;
    QDataStream stream(&state, QIODevice::WriteOnly);
    stream << 2; // version number
    stream << verticalScrollBar()->value();
    stream << horizontalScrollBar()->value();
    int line, column;
    convertPosition(document(),textCursor().position(), &line, &column);
    stream << line-1;
    stream << column;

    // store code folding state
    QList<int> foldedBlocks;
    QTextBlock block = document()->firstBlock();
    while (block.isValid()) {
        if (block.userData() && static_cast<TextEditor::TextBlockUserData*>(block.userData())->folded()) {
            int number = block.blockNumber();
            foldedBlocks += number;
        }
        block = block.next();
    }
    stream << foldedBlocks;

    return state;
}

void LiteEditorWidgetBase::verticalScrollBarRangeChanged(int minnum, int /*maxnum*/)
{
    if (!m_allowVscrollLastLine) {
        return;
    }
    QScrollBar *bar = this->verticalScrollBar();
    bar->blockSignals(true);
    int h = this->document()->size().height();
    if (h > 1) {
        h--;
    }
    bar->setMaximum(minnum+h);
    bar->blockSignals(false);
}


void LiteEditorWidgetBase::setAllowVscrollLastLine(bool b) {
    m_allowVscrollLastLine = b;
}

bool LiteEditorWidgetBase::restoreState(const QByteArray &state)
{
    if (state.isEmpty()) {
        return false;
    }
    int version;
    int vval;
    int hval;
    int lval;
    int cval;
    QDataStream stream(state);
    stream >> version;
    stream >> vval;
    stream >> hval;
    stream >> lval;
    stream >> cval;

    if (version >= 1) {
        QList<int> collapsedBlocks;
        stream >> collapsedBlocks;
        QTextDocument *doc = document();
        foreach(int blockNumber, collapsedBlocks) {
            QTextBlock block = doc->findBlockByNumber(qMax(0, blockNumber));
            if (block.isValid())
                TextEditor::BaseTextDocumentLayout::doFoldOrUnfold(block, false);
        }
        if (!collapsedBlocks.empty()) {
            this->update();
        }
    }

    m_lastCursorChangeWasInteresting = false; // avoid adding last position to history

    gotoLine(lval, cval,false);
    verticalScrollBar()->setValue(vval);
    horizontalScrollBar()->setValue(hval);
    saveCurrentCursorPositionForNavigation();

    return true;
}

void LiteEditorWidgetBase::saveCurrentCursorPositionForNavigation()
{
    m_lastCursorChangeWasInteresting = true;
    m_tempNavigationState = saveState();
}

void LiteEditorWidgetBase::slotCursorPositionChanged()
{
    if (m_lastCursorChangeWasInteresting) {
        //navigate change
        int lastLine = this->textCursor().blockNumber();
        if (lastLine != m_lastLine) {
            m_lastLine = lastLine;
            emit navigationStateChanged(m_tempNavigationState);
            m_lastCursorChangeWasInteresting = false;
        }
    } else {
        this->saveCurrentCursorPositionForNavigation();
    }
    //emit navigationStateChanged(saveState());
    /*
    if (!m_contentsChanged && m_lastCursorChangeWasInteresting) {
        //navigate change
        emit navigationStateChanged(m_tempNavigationState);
        m_lastCursorChangeWasInteresting = false;
    } else if (m_contentsChanged) {
        this->saveCurrentCursorPositionForNavigation();
    }
    */
    highlightCurrentLine();
}

void LiteEditorWidgetBase::slotSelectionChanged()
{
    QString pattern;
    QTextCursor cur = this->textCursor();

    if (cur.hasSelection()) {
        m_lastCursorChangeWasInteresting = false;
        QString text = cur.selectedText();
        cur.setPosition(cur.selectionStart());
        cur.select(QTextCursor::WordUnderCursor);
        if (text == cur.selectedText() && isIdentifierChar(*text.begin())) {
            pattern = text;
        }
    }

    pattern = QRegularExpression::escape(pattern);
    if (m_selectionExpression.pattern() != pattern) {
        m_selectionExpression.setPattern(pattern);
        if (m_findExpression.pattern().isEmpty()) scheduleSearchMarks();
        viewport()->update();
    }

    if (m_inBlockSelectionMode && !textCursor().hasSelection()) {
        m_inBlockSelectionMode = false;
        m_blockSelection.clear();
        viewport()->update();
    }
    //clearLink();
}

void LiteEditorWidgetBase::slotUpdateBlockNotify(const QTextBlock &)
{

}

void LiteEditorWidgetBase::gotoLine(int blockNumber, int column, bool center, int selection)
{
    m_lastCursorChangeWasInteresting = false;
    const QTextBlock &block = document()->findBlockByNumber(blockNumber);
    if (block.isValid()) {
        QTextCursor cursor(block);
        const int length = block.length() - 1;
        if (column >= 0 && column <= length) {
            // Protocol columns and saved cursor offsets count UTF-16 code units.
            const int position = block.position() + column;
            cursor.setPosition(position);
            if (selection > 0 && selection <= length - column) {
                cursor.setPosition(position + selection, QTextCursor::KeepAnchor);
            }
        }
        setTextCursor(cursor);
        if (center) {
            centerCursor();
        } else {
            ensureCursorVisible();
        }
    }
}

QChar LiteEditorWidgetBase::characterAt(int pos) const
{
    return document()->characterAt(pos);
}
void LiteEditorWidgetBase::setFindOption(LiteApi::FindOption *opt)
{
    if (!opt) {
        m_findExpression.setPattern("");
    } else {
        m_findExpression.setPattern(opt->useRegexp ? opt->findText : QRegularExpression::escape(opt->findText));
        auto options = QRegularExpression::PatternOptions(QRegularExpression::UseUnicodePropertiesOption);
        if (!opt->matchCase) options |= QRegularExpression::CaseInsensitiveOption;
        m_findExpression.setPatternOptions(options);
        m_findWholeWords = opt->matchWord;
        if (!m_findExpression.isValid()) {
            m_findExpression.setPattern("");
        }
    }
    scheduleSearchMarks();
    viewport()->update();
}

void LiteEditorWidgetBase::setLineWrap(bool wrap)
{
    setLineWrapMode(wrap ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
}

bool LiteEditorWidgetBase::isLineWrap() const
{
    return this->lineWrapMode() != QPlainTextEdit::NoWrap;
}

bool LiteEditorWidgetBase::event(QEvent *e)
{
    m_contentsChanged = false;
    if (e->type() == QEvent::ShortcutOverride) {
        // Let explicit bindings take precedence over Qt's alternate clipboard shortcuts.
        auto *key = static_cast<QKeyEvent *>(e);
        if ((key->key() == Qt::Key_Insert && key->matches(QKeySequence::Copy)) ||
            (key->key() == Qt::Key_Delete && key->matches(QKeySequence::Cut)))
            return false;
    }
    return QPlainTextEdit::event(e);
}

void LiteEditorWidgetBase::setVisualizeWhitespace(bool b)
{
    m_visualizeWhitespace = b;
}

void LiteEditorWidgetBase::leaveEvent(QEvent *e)
{
    clearLink();
    QPlainTextEdit::leaveEvent(e);
}

static QString simpleInfo(const QString &info, int maxLine, bool keepLastLine)
{
    QStringList lines = info.split("\n");
    if (lines.size() <= maxLine) {
        return info;
    }
    QStringList out;
    int lineCount = keepLastLine ? qMax(0, maxLine - 1) : maxLine;
    for (int i = 0; i < lineCount; i++) {
        out += lines[i];
    }
    if (keepLastLine && !lines.isEmpty()) {
        while (!out.isEmpty() && out.last().isEmpty()) {
            out.removeLast();
        }
        out += "...";
        out += lines.last();
        return out.join("\n");
    }
    while (!out.isEmpty() && out.last().isEmpty()) {
        out.removeLast();
    }
    return out.join("\n")+"\n...";
}

void LiteEditorWidgetBase::showToolTipInfo(const QPoint &pos, const QString &text, bool keepLastLine)
{
    showTipText(pos,simpleInfo(text,m_maxTipInfoLines,keepLastLine),this);
}

void LiteEditorWidgetBase::showTipText(const QPoint &pos, const QString &text, QWidget *widget)
{
    static QString last;
    static QPoint lastPos;
    if (last == text && lastPos == pos) {
        return;
    }
    last = text;
    lastPos = pos;
    QToolTip::showText(pos,text,widget);
}

void LiteEditorWidgetBase::hideTipText()
{
    QToolTip::hideText();
}


void LiteEditorWidgetBase::setNavigateHead(LiteApi::EditorNaviagteType type, const QString &msg)
{
    m_navigateManager->setType(type,msg);
    m_navigateArea->update();
}

void LiteEditorWidgetBase::insertNavigateMark(int blockNumber, LiteApi::EditorNaviagteType type, const QString &msg, const QString &tag, int offset, int selection)
{
    m_navigateManager->insertMark(blockNumber,msg,type,tag,offset,selection);
    m_navigateArea->update();
}

void LiteEditorWidgetBase::clearAllNavigateMark(LiteApi::EditorNaviagteType types, const QString &tag)
{
    m_navigateManager->clearAllNavigateMark(types, tag);
    m_navigateArea->update();
}

void LiteEditorWidgetBase::clearAllNavigateMarks()
{
    m_navigateManager->clearAll();
    m_navigateArea->update();
}

void LiteEditorWidgetBase::moveCursorVisible(bool ensureVisible)
{
    QTextCursor cursor = this->textCursor();
    if (!cursor.block().isVisible()) {
        cursor.setVisualNavigation(true);
        cursor.movePosition(QTextCursor::Up);
        this->setTextCursor(cursor);
    }
    if (ensureVisible)
        this->ensureCursorVisible();
}

void LiteEditorWidgetBase::toggleBlockVisible(const QTextBlock &block)
{
    TextEditor::BaseTextDocumentLayout *documentLayout = qobject_cast<TextEditor::BaseTextDocumentLayout*>(document()->documentLayout());

    bool visible = block.next().isVisible();
    TextEditor::BaseTextDocumentLayout::doFoldOrUnfold(block, !visible);
    documentLayout->requestUpdate();
    documentLayout->emitDocumentSizeChanged();
}

void LiteEditorWidgetBase::foldIndentChanged(QTextBlock block)
{
    if (!block.isVisible()) {
        QTextDocument *doc = document();
        TextEditor::BaseTextDocumentLayout *documentLayout = qobject_cast<TextEditor::BaseTextDocumentLayout*>(doc->documentLayout());
        block.setVisible(true);
        documentLayout->requestUpdate();
    }
}

void LiteEditorWidgetBase::updateBlock(const QTextBlock &/*block*/)
{

}

void LiteEditorWidgetBase::documentSizeChanged(QSizeF)
{

}

void LiteEditorWidgetBase::fold()
{
    QTextDocument *doc = document();
    TextEditor::BaseTextDocumentLayout *documentLayout = qobject_cast<TextEditor::BaseTextDocumentLayout*>(doc->documentLayout());
    QTextBlock block = textCursor().block();
    if (!(TextEditor::BaseTextDocumentLayout::canFold(block) && block.next().isVisible())) {
        // find the closest previous block which can fold
        int indent = TextEditor::BaseTextDocumentLayout::foldingIndent(block);
        while (block.isValid() && (TextEditor::BaseTextDocumentLayout::foldingIndent(block) >= indent || !block.isVisible()))
            block = block.previous();
    }
    if (block.isValid()) {
        TextEditor::BaseTextDocumentLayout::doFoldOrUnfold(block, false);
        this->moveCursorVisible(true);
        documentLayout->requestUpdate();
        documentLayout->emitDocumentSizeChanged();
    }
}

void LiteEditorWidgetBase::unfold()
{
    QTextDocument *doc = document();
    TextEditor::BaseTextDocumentLayout *documentLayout = qobject_cast<TextEditor::BaseTextDocumentLayout*>(doc->documentLayout());

    QTextBlock block = textCursor().block();
    while (block.isValid() && !block.isVisible())
        block = block.previous();
    TextEditor::BaseTextDocumentLayout::doFoldOrUnfold(block, true);
    this->moveCursorVisible(true);
    documentLayout->requestUpdate();
    documentLayout->emitDocumentSizeChanged();
}

void LiteEditorWidgetBase::foldAll()
{
    QTextDocument *doc = document();
    TextEditor::BaseTextDocumentLayout *documentLayout = qobject_cast<TextEditor::BaseTextDocumentLayout*>(doc->documentLayout());

    QTextBlock block = doc->firstBlock();

    while (block.isValid()) {
        if (TextEditor::BaseTextDocumentLayout::canFold(block))
            TextEditor::BaseTextDocumentLayout::doFoldOrUnfold(block, false);
        block = block.next();
    }

    moveCursorVisible(true);
    documentLayout->requestUpdate();
    documentLayout->emitDocumentSizeChanged();
    centerCursor();
}


void LiteEditorWidgetBase::unfoldAll()
{
    QTextDocument *doc = document();
    TextEditor::BaseTextDocumentLayout *documentLayout = qobject_cast<TextEditor::BaseTextDocumentLayout*>(doc->documentLayout());

    QTextBlock block = doc->firstBlock();
    while (block.isValid()) {
        if (TextEditor::BaseTextDocumentLayout::canFold(block))
            TextEditor::BaseTextDocumentLayout::doFoldOrUnfold(block, true);
        block = block.next();
    }

    moveCursorVisible(true);
    documentLayout->requestUpdate();
    documentLayout->emitDocumentSizeChanged();
    centerCursor();
}

QTextBlock LiteEditorWidgetBase::foldedBlockAt(const QPoint &pos, QRect *box) const
{
    QPointF offset(contentOffset());
    QTextBlock block = firstVisibleBlock();
    qreal top = blockBoundingGeometry(block).translated(offset).top();
    qreal bottom = top + blockBoundingRect(block).height();

    int viewportHeight = viewport()->height();

    while (block.isValid() && top <= viewportHeight) {
        QTextBlock nextBlock = block.next();
        if (block.isVisible() && bottom >= 0) {
            if (nextBlock.isValid() && !nextBlock.isVisible()) {
                QTextLayout *layout = block.layout();
                QTextLine line = layout->lineAt(layout->lineCount()-1);
                QRectF lineRect = line.naturalTextRect().translated(offset.x(), top);
                lineRect.adjust(0, 0, -1, -1);

                QRectF collapseRect(lineRect.right() + 12,
                                    lineRect.top(),
                                    fontMetrics().horizontalAdvance(QLatin1String(" {...}; ")),
                                    lineRect.height());
                if (collapseRect.contains(pos)) {
                    QTextBlock result = block;
                    if (box)
                        *box = collapseRect.toAlignedRect();
                    return result;
                } else {
                    block = nextBlock;
                    while (nextBlock.isValid() && !nextBlock.isVisible()) {
                        block = nextBlock;
                        nextBlock = block.next();
                    }
                }
            }
        }

        block = nextBlock;
        top = bottom;
        bottom = top + blockBoundingRect(block).height();
    }
    return QTextBlock();
}

void LiteEditorWidgetBase::uplinkDeployTimeout()
{
    m_lastUpToolTipPos = m_upToolTipPos;
    m_upToolTipTimer->start(m_upToolTipTime+100);
}

void LiteEditorWidgetBase::uplinkInfoTimeout()
{
    if (m_lastUpToolTipPos != m_upToolTipPos) {
        hideTipText();
        return;
    }
    QTextCursor cursor = cursorForPosition(m_upToolTipPos);
    bool findLink = false;
    if (!cursor.isNull()) {
        int pos = cursor.position();
        QRect rc = this->cursorRect(cursor);
        LiteApi::selectWordUnderCursor(cursor);
        if (cursor.hasSelection()) {
            rc.setLeft(rc.left()-(pos-cursor.selectionStart())*m_averageCharWidth);
            rc.setRight(rc.right()+(cursor.selectionEnd()-pos)*m_averageCharWidth);
            if (rc.contains(m_upToolTipPos)) {
                findLink = true;
                m_showLinkInfomation = true;
                hideTipText();
                emit updateLink(cursor,m_upToolTipPos,false);
            }
        }
    }
    if (!findLink) {
        hideTipText();
    }
}

void LiteEditorWidgetBase::stopUplinkTimer()
{
    m_showLinkInfomation = false;
    hideTipText();
    m_upToolTipTimer->stop();
    m_upToolTipDeployTimer->stop();
}

bool LiteEditorWidgetBase::isSpellCheckingAt(QTextCursor cur) const
{
    QTextBlock block = cur.block();
    if (!block.userData()) {
        return false;
    }
    TextEditor::TextBlockUserData *data = static_cast<TextEditor::TextBlockUserData*>(block.userData());
    return data->shouldSpellCheck(cur.positionInBlock());
}


void LiteEditorWidgetBase::showLink(const LiteApi::Link &link)
{
    if (link.showNav && !link.sourceInfo.isEmpty()) {
        QPoint pt = this->mapToGlobal(link.cursorPos);
        this->showToolTipInfo(pt,link.sourceInfo,link.keepLastLine);

    } else if (link.showTip && !link.targetInfo.isEmpty()) {
        QPoint pt = this->mapToGlobal(link.cursorPos);
        this->showToolTipInfo(pt,link.targetInfo,link.keepLastLine);
    }

    if (!link.showNav) {
        return;
    }

    if (!m_showLinkNavigation) {
        return;
    }

    if (m_currentLink == link) {
        return;
    }

    if (link.targetFileName.isEmpty()) {
        clearLink();
        return;
    }

    QTextEdit::ExtraSelection sel;
    sel.cursor = textCursor();
    sel.cursor.setPosition(link.linkTextStart);
    sel.cursor.setPosition(link.linkTextEnd, QTextCursor::KeepAnchor);
    sel.format.setForeground(Qt::blue);
    sel.format.setFontUnderline(true);
    setExtraSelections(LiteApi::LinkSelection,QList<QTextEdit::ExtraSelection>() << sel);
    viewport()->setCursor(Qt::PointingHandCursor);

    m_currentLink = link;
    m_linkPressed = false;
}

void LiteEditorWidgetBase::clearLink()
{
    m_showLinkNavigation = false;
    m_linkPressed = false;
    if (!m_currentLink.hasValidLinkText())
        return;

    setExtraSelections(LiteApi::LinkSelection, QList<QTextEdit::ExtraSelection>());
    viewport()->setCursor(Qt::IBeamCursor);
    m_currentLink = LiteApi::Link();
    hideTipText();
}

bool LiteEditorWidgetBase::openLink(const LiteApi::Link &link)
{
    if (!link.hasValidTarget()) {
        return false;
    }
    if (!link.targetOpenDir.isEmpty()) {
        LiteApi::IQuickOpenManager *mgr = LiteApi::getQuickOpenManager(m_liteApp);
        if (mgr) {
            LiteApi::IQuickOpenFileSystem *fileSystem = LiteApi::getQuickOpenFileSystem(mgr);
            if (fileSystem) {
                fileSystem->setRootPath(link.targetOpenDir);
                fileSystem->setPlaceholderText(link.targetOpenDirInfo);
                mgr->setCurrentFilter(fileSystem);
                QPoint pt = this->mapToGlobal(link.cursorPos);
                mgr->showPopup(&pt);
                return true;
            }
        }
    }
    auto *editors = m_liteApp->editorManager();
    const QString fileName = link.targetFileName;
    bool handled = false;
    if (LiteApi::getPlainTextEdit(editors->currentEditor()) == this) {
        emit editors->editorLinkActivated(fileName, link.targetLine, link.targetColumn, handled);
    }
    if (!handled) {
        LiteApi::gotoLine(m_liteApp, fileName, link.targetLine, link.targetColumn, true, true);
    }
    return true;
}

void LiteEditorWidgetBase::setExtraSelections(LiteApi::ExtraSelectionKind kind, const QList<QTextEdit::ExtraSelection> &selections)
{
    m_extralSelectionMap[kind] = selections;
    QList<QTextEdit::ExtraSelection> all;
    QMapIterator<LiteApi::ExtraSelectionKind,QList<QTextEdit::ExtraSelection> > i(m_extralSelectionMap);
    while(i.hasNext()) {
        i.next();
        all += i.value();
    }
    QPlainTextEdit::setExtraSelections(all);
}

QRectF LiteEditorWidgetBase::selectionRect(const QTextCursor &cursor)
{
    QRectF r;
    if (!cursor.hasSelection()) {
        r = this->cursorRect(cursor);
    } else {
        QTextDocument *doc = this->document();
        const int position = cursor.selectionStart();
        const int anchor = cursor.selectionEnd();
        const QTextBlock posBlock = doc->findBlock(position);
        const QTextBlock anchorBlock = doc->findBlock(anchor);
        if (posBlock == anchorBlock && posBlock.isValid() && posBlock.layout()->lineCount()) {
            const QTextLine posLine = posBlock.layout()->lineForTextPosition(position - posBlock.position());
            const QTextLine anchorLine = anchorBlock.layout()->lineForTextPosition(anchor - anchorBlock.position());

            const int firstLine = qMin(posLine.lineNumber(), anchorLine.lineNumber());
            const int lastLine = qMax(posLine.lineNumber(), anchorLine.lineNumber());
            const QTextLayout *layout = posBlock.layout();
            r = QRectF();
            for (int i = firstLine; i <= lastLine; ++i) {
                r |= layout->lineAt(i).rect();
                r |= layout->lineAt(i).naturalTextRect(); // might be bigger in the case of wrap not enabled
            }
            r.translate(blockBoundingRect(posBlock).topLeft());
        } else {
            qDebug() << "error";
//            QRectF anchorRect = rectForPosition(cursor.selectionEnd());
//            r |= anchorRect;
//            r |= boundingRectOfFloatsInSelection(cursor);
//            QRectF frameRect(doc->documentLayout()->frameBoundingRect(cursor.currentFrame()));
//            r.setLeft(frameRect.left());
//            r.setRight(frameRect.right());
        }
        if (r.isValid())
            r.adjust(-1, -1, 1, 1);
    }
    return r;
}

void LiteEditorWidgetBase::testUpdateLink(QMouseEvent *e)
{
    if (!m_mouseNavigation) {
        return;
    }
    bool findLink = false;
    if (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)) {
        // Link emulation behaviour for 'go to definition'
        QTextCursor cursor = cursorForPosition(e->pos());
        if (!cursor.isNull()) {
            int pos = cursor.position();
            QRect rc = this->cursorRect(cursor);
            LiteApi::selectWordUnderCursor(cursor);
            if (cursor.hasSelection()) {
                rc.setLeft(rc.left()-(pos-cursor.selectionStart())*m_averageCharWidth);
                rc.setRight(rc.right()+(cursor.selectionEnd()-pos)*m_averageCharWidth);
                if (rc.contains(e->pos())) {
                    findLink = true;
                    m_showLinkNavigation = true;
                    emit updateLink(cursor,e->pos(),true);
                }
            }
        }
    }
    if (!findLink) {
        clearLink();
    }
}

void LiteEditorWidgetBase::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        this->clearBlockSelection();

        QTextBlock foldedBlock = foldedBlockAt(e->pos());
        if (foldedBlock.isValid()) {
            toggleBlockVisible(foldedBlock);
            viewport()->setCursor(Qt::IBeamCursor);
        }
        if (m_mouseNavigation) {
            if (this->m_currentLink.hasValidTarget()) {
                this->m_linkPressed = true;
            }
            m_uplinkSkip = true;
            this->stopUplinkTimer();
        }
    } else if (e->button() == Qt::RightButton) {
        int eventCursorPosition = cursorForPosition(e->pos()).position();
        if (eventCursorPosition < textCursor().selectionStart()
                || eventCursorPosition > textCursor().selectionEnd()) {
            setTextCursor(cursorForPosition(e->pos()));
        }
    }
    QPlainTextEdit::mousePressEvent(e);
}

void LiteEditorWidgetBase::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_mouseNavigation && m_linkPressed
        && (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))
        && !(e->modifiers() & Qt::ShiftModifier)
        && e->button() == Qt::LeftButton) {
        if (openLink(m_currentLink)) {
            clearLink();
            return;
        }
    }
    QPlainTextEdit::mouseReleaseEvent(e);
}

void LiteEditorWidgetBase::mouseMoveEvent(QMouseEvent *e)
{
    testUpdateLink(e);

    if (e->buttons() == Qt::NoButton) {
        const QTextBlock collapsedBlock = foldedBlockAt(e->pos());
        if (collapsedBlock.isValid() && !m_mouseOnFoldedMarker) {
            m_mouseOnFoldedMarker = true;
            viewport()->setCursor(Qt::PointingHandCursor);
        } else if (!collapsedBlock.isValid() && m_mouseOnFoldedMarker) {
            m_mouseOnFoldedMarker = false;
            viewport()->setCursor(Qt::IBeamCursor);
        }
    } else {
        QPlainTextEdit::mouseMoveEvent(e);
        if (e->modifiers() & Qt::AltModifier) {
            if (!m_inBlockSelectionMode) {
                m_blockSelection.fromSelection(this->tabSettings(), textCursor());
                m_inBlockSelectionMode = true;
            } else {
                QTextCursor cursor = textCursor();

                // get visual column
                int column = this->tabSettings().columnAt(
                            cursor.block().text(), cursor.positionInBlock());
                if (cursor.positionInBlock() == cursor.block().length()-1)
                    column += (e->pos().x() - cursorRect().center().x())/QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' '));
                m_blockSelection.moveAnchor(cursor.blockNumber(), column);
                setTextCursor(m_blockSelection.selection(this->tabSettings()));
                viewport()->update();
            }
        }
    }
    if (viewport()->cursor().shape() == Qt::BlankCursor)
        viewport()->setCursor(Qt::IBeamCursor);
}

bool LiteEditorWidgetBase::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        if (QApplication::keyboardModifiers() & Qt::ControlModifier) {
            return true;
        }
        const QHelpEvent *he = static_cast<QHelpEvent*>(e);
        m_upToolTipPos = he->pos();
        m_upToolTipDeployTimer->start(m_upToolTipTime);
        return true;
    }
    return QPlainTextEdit::viewportEvent(e);
}

void LiteEditorWidgetBase::inputMethodEvent(QInputMethodEvent *e)
{
    m_inputCursorOffset = e->preeditString().length();
    QPlainTextEdit::inputMethodEvent(e);
}

static void fillBackground(QPainter *p, const QRectF &rect, QBrush brush, QRectF gradientRect = QRectF())
{
    p->save();
    if (brush.style() >= Qt::LinearGradientPattern && brush.style() <= Qt::ConicalGradientPattern) {
        if (!gradientRect.isNull()) {
            QTransform m = QTransform::fromTranslate(gradientRect.left(), gradientRect.top());
            m.scale(gradientRect.width(), gradientRect.height());
            brush.setTransform(m);
            const_cast<QGradient *>(brush.gradient())->setCoordinateMode(QGradient::LogicalMode);
        }
    } else {
        p->setBrushOrigin(rect.topLeft());
    }
    p->fillRect(rect, brush);
    p->restore();
}

static QString blockSearchText(const QTextBlock &block)
{
    QString text = block.text();
    text.replace(QChar::Nbsp, QLatin1Char(' '));
    return text;
}

static QRegularExpressionMatch nextHighlightMatch(QRegularExpressionMatchIterator &matches,
                                                    QStringView text, bool wholeWords)
{
    while (matches.hasNext()) {
        const auto match = matches.next();
        const auto start = match.capturedStart();
        const auto end = match.capturedEnd();
        if (start == end) {
            continue;
        }
        if (wholeWords && ((start != 0 && isIdentifierChar(text.at(start - 1)))
                        || (end != text.length() && isIdentifierChar(text.at(end))))) {
            continue;
        }
        return match;
    }
    return {};
}

void LiteEditorWidgetBase::paintEvent(QPaintEvent *e)
{  
    QPainter painter(viewport());
    QTextDocument *doc = this->document();
    QTextCursor cursor = textCursor();

    const QFontMetricsF fm(this->font());
    qreal averageCharWidth = fm.averageCharWidth();
    int charOffsetX = this->document()->documentMargin()- this->horizontalScrollBar()->value();

    bool hasSelection = cursor.hasSelection();
    int selectionStart = cursor.selectionStart();
    int selectionEnd = cursor.selectionEnd();

    QTextBlock block = firstVisibleBlock();
    QPointF offset = contentOffset();
    qreal offsetX = offset.x();

    //QPlainTextEdit::paintEvent
    QRect er = e->rect();
    QRect viewportRect = viewport()->rect();
    qreal viewportOffsetLeft = viewportRect.left()-offsetX;
    qreal viewportOffsetRight = viewportRect.right()-offsetX;

    painter.setPen(this->palette().color(QPalette::Text));
    painter.fillRect(er,this->palette().brush(QPalette::Base));

    bool editable = !isReadOnly();

    qreal maximumWidth = document()->documentLayout()->documentSize().width();

    // Set a brush origin so that the WaveUnderline knows where the wave started
    painter.setBrushOrigin(offset);

    // keep right margin clean from full-width selection
    int maxX = offset.x() + qMax((qreal)viewportRect.width(), maximumWidth)
               - document()->documentMargin();
    er.setRight(qMin(er.right(), maxX));
    painter.setClipRect(er);


    QAbstractTextDocumentLayout::PaintContext context = getPaintContext();

    static bool bc = true;
    bc = !bc;
    context.cursorPosition = bc ? -1 : cursor.position();
    if (!hasFocus()) {
        context.cursorPosition = -1;
    }

    int blockSelectionIndex = -1;
    if (m_inBlockSelectionMode
        && context.selections.count() && context.selections.last().cursor == textCursor()) {
        blockSelectionIndex = context.selections.size()-1;
        context.selections[blockSelectionIndex].format.clearBackground();
    }

    const bool highlightingSearch = !m_findExpression.pattern().isEmpty();
    const auto &highlightExpression = highlightingSearch ? m_findExpression : m_selectionExpression;
    const bool hasHighlightExpression = !highlightExpression.pattern().isEmpty();
    const bool highlightWholeWords = !highlightingSearch || m_findWholeWords;

    while (block.isValid()) {
        QRectF r = blockBoundingRect(block).translated(offset);

        if (!block.isVisible()) {
            offset.ry() += r.height();
            block = block.next();
            continue;
        }

        QTextLayout *layout = block.layout();
        if (!layout->cacheEnabled()) {
            layout->setCacheEnabled(true);
        }

        if (r.bottom() >= er.top() && r.top() <= er.bottom()) {
            QTextBlockFormat blockFormat = block.blockFormat();

            QBrush bg = blockFormat.background();
            if (bg != Qt::NoBrush) {
                QRectF contentsRect = r;
                contentsRect.setWidth(qMax(r.width(), maximumWidth));
                fillBackground(&painter, contentsRect, bg);
            }

            QVector<QTextLayout::FormatRange> selections;
            QVector<QTextLayout::FormatRange> prioritySelections;

            int blpos = block.position();
            int bllen = block.length();

            for (int i = 0; i < context.selections.size(); ++i) {
                const QAbstractTextDocumentLayout::Selection &range = context.selections.at(i);
                const int selStart = range.cursor.selectionStart() - blpos;
                const int selEnd = range.cursor.selectionEnd() - blpos;
                if (selStart < bllen && selEnd >= 0
                    && selEnd >= selStart) {
                    QTextLayout::FormatRange o;
                    o.start = selStart;
                    o.length = selEnd - selStart;
                    o.format = range.format;
                    if (i == blockSelectionIndex) {
                        QString text = block.text();
                        const TextEditor::TabSettings &ts = this->tabSettings();
                        o.start = ts.positionAtColumn(text, m_blockSelection.firstVisualColumn);
                        o.length = ts.positionAtColumn(text,m_blockSelection.lastVisualColumn) - o.start;
                    }
//                    if ((hasSelection && i == context.selections.size()-1)
//                        || (o.format.foreground().style() == Qt::NoBrush
//                        && o.format.underlineStyle() != QTextCharFormat::NoUnderline
//                        && o.format.background() == Qt::NoBrush)) {
//                        prioritySelections.append(o);
//                    } else {
                        selections.append(o);
                   // }
                } else if (!range.cursor.hasSelection() && range.format.hasProperty(QTextFormat::FullWidthSelection)
                           && block.contains(range.cursor.position())) {
                    // for full width selections we don't require an actual selection, just
                    // a position to specify the line. that's more convenience in usage.
                    QTextLayout::FormatRange o;
                    QTextLine l = layout->lineForTextPosition(range.cursor.position() - blpos);
                    o.start = l.textStart();
                    o.length = l.textLength();
                    if (o.start + o.length == bllen - 1)
                        ++o.length; // include newline
                    o.format = range.format;
                    selections.append(o);
                }
            }
            selections += prioritySelections;
//            for (int i = 0; i < context.selections.size(); ++i) {
//                const QAbstractTextDocumentLayout::Selection &range = context.selections.at(i);
//                const int selStart = range.cursor.selectionStart() - blpos;
//                const int selEnd = range.cursor.selectionEnd() - blpos;
//                if (!hasSelection && range.cursor.selectionEnd() == selectionEnd) {
//                    continue;
//                }
//                if (selStart < bllen && selEnd > 0
//                    && selEnd > selStart) {
//                    QTextLayout::FormatRange o;
//                    o.start = selStart;
//                    o.length = selEnd - selStart;
//                    QTextCharFormat formatCopy(range.format);
//                    formatCopy.clearForeground();
//                    o.format = formatCopy;
//                    if (!o.format.hasProperty(LiteEditorWidgetBase::MatchBrace)) {
//                        //o.format.setForeground(palette().highlightedText());
//                        o.format.setBackground(palette().highlight());
//                    }
//                    selections.append(o);
//                } else if (!range.cursor.hasSelection() && range.format.hasProperty(QTextFormat::FullWidthSelection)
//                           && block.contains(range.cursor.position())) {
//                    // for full width selections we don't require an actual selection, just
//                    // a position to specify the line. that's more convenience in usage.
//                    QTextLayout::FormatRange o;
//                    QTextLine l = layout->lineForTextPosition(range.cursor.position() - blpos);
//                    o.start = l.textStart();
//                    o.length = l.textLength();
//                    if (o.start + o.length == bllen - 1)
//                        ++o.length; // include newline
//                    o.format = range.format;
//                    selections.append(o);
//                }
//            }
            if (block == textCursor().block()) {
                QTextLine l = layout->lineForTextPosition(textCursor().positionInBlock());
                QRectF rr = l.rect();
                rr.moveTop(rr.top() + r.top());
                rr.setLeft(offset.x());
                rr.setRight(viewportRect.width() - offset.x());
                painter.fillRect(rr, m_currentLineBackground);
            }
            bool findSelectionMark = false;
            if (hasHighlightExpression) {
                painter.save();
                QColor color(this->palette().color(QPalette::Text));
                color.setAlpha(128);
                painter.setPen(color);
                const QString text = blockSearchText(block);
                int firstVisible = 0;
                int lastVisible = text.size();
                if (layout->lineCount() == 1 && block.textDirection() == Qt::LeftToRight &&
                    std::all_of(text.cbegin(), text.cend(), [](QChar ch) {
                        return ch == QLatin1Char('\t') || (ch.unicode() >= 0x20 && ch.unicode() <= 0x7e);
                    })) {
                    // Cursor positions increase with x on this unwrapped, left-to-right line.
                    const auto line = layout->lineAt(0);
                    firstVisible = line.xToCursor(viewportOffsetLeft);
                    lastVisible = line.xToCursor(viewportOffsetRight);
                }
                // Painting proceeds left to right even when the search is backward.
                auto matches = highlightExpression.globalMatch(text);
                for (auto match = nextHighlightMatch(matches, text, highlightWholeWords);
                     match.hasMatch(); match = nextHighlightMatch(matches, text, highlightWholeWords)) {
                    findSelectionMark = true;
                    const int start = match.capturedStart();
                    const int end = match.capturedEnd();
                    if (end < firstVisible || start > lastVisible) continue;
                    if (!highlightingSearch && selectionStart == blpos + start && selectionEnd == blpos + end) {
                        continue;
                    }
                    QTextLine l = layout->lineForTextPosition(start);
                    qreal left = l.cursorToX(start);
                    qreal right = l.cursorToX(end);
                    if (right >= viewportOffsetLeft && left <= viewportOffsetRight) {
                         painter.drawRoundedRect(offsetX+left,r.top()+l.y(),right-left,l.height(),3,3);
                    }
                }
                painter.restore();
            }
            TextEditor::BaseTextDocumentLayout::userData(block)->setFindExpressionMark(findSelectionMark);

            QRectF blockSelectionCursorRect;
            if (m_inBlockSelectionMode
                    && block.position() >= m_blockSelection.firstBlock.block().position()
                    && block.position() <= m_blockSelection.lastBlock.block().position()) {
                QString text = block.text();
                const TextEditor::TabSettings &ts = this->tabSettings();
                qreal spacew = QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' '));

                int offset = 0;
                int relativePos  =  ts.positionAtColumn(text, m_blockSelection.firstVisualColumn, &offset);
                QTextLine line = layout->lineForTextPosition(relativePos);
                qreal x = line.cursorToX(relativePos) + offset * spacew;

                int eoffset = 0;
                int erelativePos  =  ts.positionAtColumn(text, m_blockSelection.lastVisualColumn, &eoffset);
                QTextLine eline = layout->lineForTextPosition(erelativePos);
                qreal ex = eline.cursorToX(erelativePos) + eoffset * spacew;

                QRectF rr = line.naturalTextRect();
                rr.moveTop(rr.top() + r.top());
                rr.setLeft(r.left() + x);
                if (line.lineNumber() == eline.lineNumber())
                    rr.setRight(r.left() + ex);
                painter.fillRect(rr, palette().highlight());
                if ((m_blockSelection.anchor == TextEditor::BaseTextBlockSelection::TopLeft
                        && block == m_blockSelection.firstBlock.block())
                        || (m_blockSelection.anchor == TextEditor::BaseTextBlockSelection::BottomLeft
                            && block == m_blockSelection.lastBlock.block())
                        ) {
                    rr.setRight(rr.left()+2);
                    blockSelectionCursorRect = rr;
                }
                for (int i = line.lineNumber() + 1; i < eline.lineNumber(); ++i) {
                    rr = layout->lineAt(i).naturalTextRect();
                    rr.moveTop(rr.top() + r.top());
                    rr.setLeft(r.left() + x);
                    painter.fillRect(rr, palette().highlight());
                }

                rr = eline.naturalTextRect();
                rr.moveTop(rr.top() + r.top());
                rr.setRight(r.left() + ex);
                if (line.lineNumber() != eline.lineNumber())
                    painter.fillRect(rr, palette().highlight());
                if ((m_blockSelection.anchor == TextEditor::BaseTextBlockSelection::TopRight
                     && block == m_blockSelection.firstBlock.block())
                        || (m_blockSelection.anchor == TextEditor::BaseTextBlockSelection::BottomRight
                            && block == m_blockSelection.lastBlock.block())) {
                    rr.setLeft(rr.right()-2);
                    blockSelectionCursorRect = rr;
                }
            }

            bool drawCursor = ( editable
                               && context.cursorPosition >= blpos
                               && context.cursorPosition < blpos + bllen);

            bool drawCursorAsBlock = drawCursor && overwriteMode() ;

            if (drawCursorAsBlock) {
                if (context.cursorPosition == blpos + bllen - 1) {
                    drawCursorAsBlock = false;
                } else {
                    QTextLayout::FormatRange o;
                    o.start = context.cursorPosition - blpos;
                    o.length = 1;
                    o.format.setForeground(palette().base());
                    o.format.setBackground(palette().text());                    
                    selections.append(o);
                }
            }

            QRect clip = er;
            clip.setTop(r.top());
            clip.setBottom(r.bottom());
            layout->draw(&painter, offset, selections, clip);

            if (!m_inBlockSelectionMode) {
                if ((drawCursor && !drawCursorAsBlock)
                    || (editable && context.cursorPosition < -1
                        && !layout->preeditAreaText().isEmpty())) {
                    int cpos = context.cursorPosition+m_inputCursorOffset;
                    if (cpos < -1)
                        cpos = layout->preeditAreaPosition() - (cpos + 2);
                    else
                        cpos -= blpos;
                    layout->drawCursor(&painter, offset, cpos, cursorWidth());
                }
            }

#ifndef Q_OS_MAC
            if (blockSelectionCursorRect.isValid())
                painter.fillRect(blockSelectionCursorRect, palette().text());
#endif
        }

        //draw indent line
        if (m_indentLineVisible) {
            QString text = block.text();
            int pos = text.length();
            for (int i = 0; i < pos; i++) {
                if (!text.at(i).isSpace()) {
                    pos = i;
                    break;
                }
            }

            QTextLine line = layout->lineForTextPosition(pos);
            int kt = r.top()+1;
            int kb = r.top()+line.height()-1;
            int k = line.cursorToX(pos)/averageCharWidth;

            painter.save();
            painter.setPen(QPen(m_indentLineForeground,1,Qt::DotLine));
            for (int i = 0; i < k; i+=m_nTabSize) {
                int xoff = charOffsetX+averageCharWidth*i;
                painter.drawLine(xoff,kt,xoff,kb);
            }
            painter.restore();
        }
        if (m_visualizeWhitespace) {
            QString text = block.text();
            painter.save();
            for (int i = 0; i < text.length(); i++) {
                QTextLine line = layout->lineForTextPosition(i);
                if (line.cursorToX(i) > er.right()) {
                    break;
                }
                if (text.at(i) == '\t') {
                     painter.setPen(QPen(m_visualizeWhitespaceForeground,1));
                     QTextLine line = layout->lineForTextPosition(i);
                     QRectF lineRect = line.naturalTextRect().translated(offset.x(), r.top());
                     qreal left = line.cursorToX(i)+offset.x()+2;
                     qreal right = line.cursorToX(i+1)+offset.x()-4;
                     qreal y = lineRect.top()+line.height()/2;
                     painter.drawLine(left,y,right,y);
                     painter.drawLine(right-4,y-4,right,y);
                     painter.drawLine(right-4,y+4,right,y);
                } else if (text.at(i).isSpace()) {
                    painter.setPen(QPen(m_visualizeWhitespaceForeground,2));
                    QTextLine line = layout->lineForTextPosition(i);
                    QRectF lineRect = line.naturalTextRect().translated(offset.x(), r.top());
                    qreal left = line.cursorToX(i)+offset.x();
                    qreal right = line.cursorToX(i+1)+offset.x();
                    qreal y = lineRect.top()+line.height()/2;
                    painter.drawPoint(left+(right-left)/2,y);
                }
            }
            painter.restore();
        }
        QTextBlock nextBlock = block.next();
        //draw wrap
        int lineCount = layout->lineCount();
        if (lineCount >= 2 || !nextBlock.isValid()) {
            painter.save();
            painter.setPen(Qt::lightGray);
            for (int i = 0; i < lineCount-1; ++i) { // paint line wrap indicator
                QTextLine line = layout->lineAt(i);
                QRectF lineRect = line.naturalTextRect().translated(offset.x(), r.top());
                QChar visualArrow((ushort)0x21b5);
                painter.drawText(QPointF(lineRect.right(),
                                         lineRect.top() + line.ascent()),
                                 visualArrow);
            }
            if (m_eofVisible && !nextBlock.isValid()) { // paint EOF symbol
                QTextLine line = layout->lineAt(lineCount-1);
                QRectF lineRect = line.naturalTextRect().translated(offset.x(), r.top());
                int h = 4;
                lineRect.adjust(0, 0, -1, -1);
                QPainterPath path;
                QPointF pos(lineRect.topRight() + QPointF(h+4, line.ascent()));
                path.moveTo(pos);
                path.lineTo(pos + QPointF(-h, -h));
                path.lineTo(pos + QPointF(0, -2*h));
                path.lineTo(pos + QPointF(h, -h));
                path.closeSubpath();
                painter.setBrush(painter.pen().color());
                painter.drawPath(path);
            }
            painter.restore();
        }

        //draw fold text ...
        QTextBlock nextVisibleBlock = nextBlock;

        if (!nextVisibleBlock.isVisible()) {
            // invisible blocks do have zero line count
            nextVisibleBlock = doc->findBlockByLineNumber(nextVisibleBlock.firstLineNumber());
            // paranoia in case our code somewhere did not set the line count
            // of the invisible block to 0
            while (nextVisibleBlock.isValid() && !nextVisibleBlock.isVisible())
                nextVisibleBlock = nextVisibleBlock.next();
        }

        if (nextBlock.isValid() && !nextBlock.isVisible()) {

            bool selectThis = (hasSelection
                               && nextBlock.position() >= selectionStart
                               && nextBlock.position() < selectionEnd);
            if (selectThis) {
                painter.save();
                painter.setBrush(palette().highlight());
            }

            QTextLayout *layout = block.layout();
            QTextLine line = layout->lineAt(layout->lineCount()-1);
            QRectF lineRect = line.naturalTextRect().translated(offset.x(), r.top());
            lineRect.adjust(0, 0, -1, -1);

            QRectF collapseRect(lineRect.right() + 12,
                                lineRect.top(),
                                fontMetrics().horizontalAdvance(QLatin1String(" {...}; ")),
                                lineRect.height());
            painter.setRenderHint(QPainter::Antialiasing, true);
            painter.translate(.5, .5);
            painter.drawRoundedRect(collapseRect.adjusted(0, 0, 0, -1), 3, 3);
            painter.setRenderHint(QPainter::Antialiasing, false);
            painter.translate(-.5, -.5);

            QString replacement = QLatin1String("...");

            if (TextEditor::TextBlockUserData *nextBlockUserData = TextEditor::BaseTextDocumentLayout::testUserData(nextBlock)) {
                if (nextBlockUserData->foldingStartIncluded())
                    replacement.prepend(nextBlock.text().trimmed().left(1));
            }

            block = nextVisibleBlock.previous();
            if (!block.isValid())
                block = doc->lastBlock();

            if (TextEditor::TextBlockUserData *blockUserData = TextEditor::BaseTextDocumentLayout::testUserData(block)) {
                if (blockUserData->foldingEndIncluded()) {
                    QString right = block.text().trimmed();
                    if (right.endsWith(QLatin1Char(';'))) {
                        right.chop(1);
                        right = right.trimmed();
                        replacement.append(right.right(right.endsWith(QLatin1Char('/')) ? 2 : 1));
                        replacement.append(QLatin1Char(';'));
                    } else {
                        replacement.append(right.right(right.endsWith(QLatin1Char('/')) ? 2 : 1));
                    }
                }
            }

            if (selectThis)
                painter.setPen(palette().highlightedText().color());
            painter.drawText(collapseRect, Qt::AlignCenter, replacement);
            if (selectThis)
                painter.restore();
        }

        offset.ry() += r.height();

        if (offset.y() > viewportRect.height())
            break;
        block = block.next();
    }

    if (backgroundVisible() && !block.isValid() && offset.y() <= er.bottom()
        && (centerOnScroll() || verticalScrollBar()->maximum() == verticalScrollBar()->minimum())) {
        painter.fillRect(QRect(QPoint((int)er.left(), (int)offset.y()), er.bottomRight()), palette().brush(QPalette::Window));
    }

    if (m_rightLineVisible) {
        int xoff = charOffsetX+averageCharWidth*m_rightLineWidth;
        painter.save();
        painter.setPen(QPen(m_indentLineForeground,1,Qt::DotLine));
        painter.drawLine(xoff,0,xoff,rect().height());
        painter.restore();
    }
}

static constexpr int searchMarkBlocksPerBatch = 2048;

void LiteEditorWidgetBase::scheduleSearchMarks()
{
    // Mark positions from the old query or document are no longer valid.
    if (!m_searchMarkTimer.isActive() || m_searchMarkBatchActive) {
        clearAllNavigateMark(LiteApi::EditorNaviagteType(LiteApi::EditorNavigateFind | LiteApi::EditorNavigateSelection));
    }
    m_nextSearchMarkBlock = QTextBlock();
    m_searchMarkBatchActive = false;
    if (m_findExpression.pattern().isEmpty() && m_selectionExpression.pattern().isEmpty()) {
        m_searchMarkTimer.stop();
    } else if (document()->blockCount() > searchMarkBlocksPerBatch) {
        m_searchMarkTimer.start(75);
    } else {
        m_searchMarkTimer.stop();
        updateSearchMarks();
    }
}

void LiteEditorWidgetBase::updateSearchMarks()
{
    const auto type = m_findExpression.pattern().isEmpty() ? LiteApi::EditorNavigateSelection
                                                          : LiteApi::EditorNavigateFind;
    QTextBlock block = m_nextSearchMarkBlock.isValid() ? m_nextSearchMarkBlock : document()->begin();
    QTextCursor cur;
    for (int i = 0; i < searchMarkBlocksPerBatch && block.isValid(); ++i, block = block.next()) {
        if (!checkFindOrSelectionMarkBlock(block, type, cur)) continue;

        const int line = block.blockNumber();
        const QString label = QString("%1: %2").arg(line + 1).arg(block.text());
        m_navigateManager->insertMark(line, label, type, {}, cur.selectionStart() - block.position(),
                                      cur.selectionEnd() - cur.selectionStart());
    }
    m_nextSearchMarkBlock = block;
    m_searchMarkBatchActive = block.isValid();
    if (m_searchMarkBatchActive) {
        m_searchMarkTimer.start(1);
    } else {
        m_navigateArea->update();
    }
}

bool LiteEditorWidgetBase::checkFindOrSelectionMarkBlock(
    const QTextBlock &block, LiteApi::EditorNaviagteType type, QTextCursor &cur) const
{
    const bool isFind = type == LiteApi::EditorNavigateFind;
    if (!isFind && type != LiteApi::EditorNavigateSelection) return false;
    const auto &expression = isFind ? m_findExpression : m_selectionExpression;
    const QString text = blockSearchText(block);
    auto matches = expression.globalMatch(text);
    const auto match = nextHighlightMatch(matches, text, !isFind || m_findWholeWords);
    if (!match.hasMatch()) return false;
    cur = QTextCursor(block);
    cur.setPosition(block.position() + match.capturedStart());
    cur.setPosition(block.position() + match.capturedEnd(), QTextCursor::KeepAnchor);
    return true;
}
