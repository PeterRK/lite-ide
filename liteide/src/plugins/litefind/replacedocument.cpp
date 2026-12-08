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
// Module: replacedocument.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "replacedocument.h"
#include "fileutil/atomicfile.h"

#include <QFile>
#include <QPlainTextEdit>
#include <QStringConverter>
#include <algorithm>
#include <optional>

bool Find::replaceInDocument(LiteApi::IApplication *app, const QString &fileName, const QString &text,
                             QList<SearchResultItem> &items)
{
    LiteApi::IEditor *editor = app->editorManager()->findEditor(fileName, true);
    QPlainTextEdit *edit = LiteApi::getPlainTextEdit(editor);
    QString source;
    std::optional<QStringConverter::Encoding> bom;
    if (edit) {
        if (editor->isReadOnly()) return false;
        source = edit->document()->toRawText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    } else {
        QFile file(fileName);
        if (!file.open(QIODevice::ReadOnly)) return false;
        const QByteArray data = file.readAll();
        if (file.error() != QFileDevice::NoError) return false;
        bom = QStringConverter::encodingForData(data);
        QStringDecoder decoder(bom.value_or(QStringConverter::Utf8), QStringConverter::Flag::Stateless);
        source = decoder(data);
        if (decoder.hasError()) return false;
    }

    // Search offsets are UTF-16 code units on the original line. Validate the
    // complete line before applying its results to a possibly changed document.
    std::sort(items.begin(), items.end(), [](const auto &left, const auto &right) {
        if (left.lineNumber != right.lineNumber) return left.lineNumber < right.lineNumber;
        return left.textMarkPos < right.textMarkPos;
    });
    struct Change {
        qsizetype start;
        qsizetype length;
    };
    QList<Change> changes;
    qsizetype lineStart = 0;
    int lineNumber = 1;
    for (qsizetype first = 0; first < items.size();) {
        auto lineEnd = source.indexOf(QLatin1Char('\n'), lineStart);
        while (lineNumber < items[first].lineNumber && lineEnd >= 0) {
            lineStart = lineEnd + 1;
            lineEnd = source.indexOf(QLatin1Char('\n'), lineStart);
            ++lineNumber;
        }
        if (lineNumber != items[first].lineNumber) return false;
        if (lineEnd < 0) {
            lineEnd = source.size();
        } else if (lineEnd > lineStart && source.at(lineEnd - 1) == QLatin1Char('\r')) {
            --lineEnd;
        }
        const QStringView line = QStringView(source).mid(lineStart, lineEnd - lineStart);

        qsizetype last = first;
        qsizetype previousEnd = 0;
        QString updatedLine;
        while (last < items.size() && items[last].lineNumber == lineNumber) {
            auto &item = items[last++];
            const auto start = item.textMarkPos;
            const auto length = item.textMarkLength;
            if (item.text != line || start < previousEnd || length < 0 || length > line.size() - start) {
                return false;
            }
            changes.append({lineStart + start, length});
            updatedLine += line.mid(previousEnd, start - previousEnd);
            item.textMarkPos = updatedLine.size();
            item.textMarkLength = text.size();
            updatedLine += text;
            previousEnd = start + length;
        }
        updatedLine += line.mid(previousEnd);
        while (first < last) items[first++].text = updatedLine;
    }

    if (edit) {
        // Keep existing unsaved changes in the editor. Save only a previously
        // clean editor that this replacement has modified.
        const bool wasModified = editor->isModified();
        QTextCursor cursor(edit->document());
        cursor.beginEditBlock();
        for (auto it = changes.crbegin(); it != changes.crend(); ++it) {
            cursor.setPosition(it->start);
            cursor.setPosition(it->start + it->length, QTextCursor::KeepAnchor);
            cursor.insertText(text);
        }
        cursor.endEditBlock();
        if (!wasModified && editor->isModified()) {
            app->editorManager()->saveEditor(editor, false);
            return !editor->isModified();
        }
        return true;
    }

    QString updated;
    qsizetype next = 0;
    for (const auto &change : changes) {
        updated += QStringView(source).mid(next, change.start - next);
        updated += text;
        next = change.start + change.length;
    }
    updated += QStringView(source).mid(next);
    QByteArray data;
    if (bom) {
        QStringEncoder encoder(*bom, QStringConverter::Flag::WriteBom);
        data = encoder(updated);
        if (encoder.hasError()) return false;
    } else {
        data = updated.toUtf8();
    }
    const QString error = FileUtil::writeFileAtomically(fileName, data);
    if (!error.isEmpty()) app->appendLog("Find", QString("Cannot save %1: %2").arg(fileName, error), true);
    return error.isEmpty();
}
