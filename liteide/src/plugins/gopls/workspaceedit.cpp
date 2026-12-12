#include "workspaceedit.h"
#include "editorutil/editorutil.h"
#include "fileutil/fileutil.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QSaveFile>
#include <QSet>
#include <QStringDecoder>
#include <QTextCursor>
#include <QTextDocument>
#include <QUrl>
#include <algorithm>
#include <memory>
#include <vector>

namespace {
struct TextEdit {
    qsizetype start;
    qsizetype end;
    QString text;
};

qsizetype textOffset(const QString &text, const QList<qsizetype> &starts, const QJsonValue &position)
{
    const auto point = position.toObject();
    const int line = point.value("line").toInt(-1);
    const int column = point.value("character").toInt(-1);
    if (line < 0 || line >= starts.size() || column < 0) return -1;
    qsizetype end = line + 1 < starts.size() ? starts.at(line + 1) - 1 : text.size();
    if (end > starts.at(line) && text.at(end - 1) == u'\r') --end;
    if (column > end - starts.at(line)) return -1;
    const auto offset = starts.at(line) + column;
    if (offset < end && text.at(offset).isLowSurrogate()) return -1;
    return offset;
}

bool parseTextEdits(const QString &text, const QJsonArray &edits, QList<TextEdit> &result)
{
    QList<qsizetype> starts{0};
    for (qsizetype i = 0; i < text.size(); ++i)
        if (text.at(i) == u'\n') starts.append(i + 1);

    for (const auto &value : edits) {
        const auto edit = value.toObject();
        const auto range = edit.value("range").toObject();
        const auto start = textOffset(text, starts, range.value("start"));
        const auto end = textOffset(text, starts, range.value("end"));
        if (start < 0 || end < start || !edit.value("newText").isString()) return false;
        result.append({start, end, edit.value("newText").toString()});
    }
    std::stable_sort(result.begin(), result.end(), [](const TextEdit &a, const TextEdit &b) {
        return a.start < b.start || (a.start == b.start && a.end < b.end);
    });
    for (qsizetype i = 1; i < result.size(); ++i)
        if (result.at(i - 1).end > result.at(i).start) return false;
    return true;
}
}

QString GoWorkspace::applyEdit(const QJsonObject &workspaceEdit, const Lookup &lookup)
{
    if ((workspaceEdit.contains("documentChanges") && !workspaceEdit.value("documentChanges").isArray()) ||
        (workspaceEdit.contains("changes") && !workspaceEdit.value("changes").isObject()))
        return QCoreApplication::translate("GoplsPlugin", "Unsupported Go workspace edit.");
    QJsonArray changes = workspaceEdit.value("documentChanges").toArray();
    const auto unversioned = workspaceEdit.value("changes").toObject();
    for (auto it = unversioned.begin(); it != unversioned.end(); ++it)
        changes.append(QJsonObject{{"textDocument", QJsonObject{{"uri", it.key()}}}, {"edits", it.value()}});

    struct PreparedEdit {
        QTextDocument *document = nullptr;
        QList<TextEdit> edits;
        std::unique_ptr<QSaveFile> file;
    };
    std::vector<PreparedEdit> prepared;
    QSet<QString> targets;
    for (const auto &value : changes) {
        const auto change = value.toObject();
        const auto identifier = change.value("textDocument").toObject();
        const QString uri = identifier.value("uri").toString();
        const auto url = QUrl(uri);
        if (!url.isLocalFile() || !change.value("edits").isArray())
            return QCoreApplication::translate("GoplsPlugin", "Unsupported Go workspace edit.");

        const QString path = url.toLocalFile();
        const QFileInfo info(path);
        const QString canonical = info.canonicalFilePath();
        const QString target = canonical.isEmpty() ? info.absoluteFilePath() : canonical;
        const QString identity = FileUtil::fileIdentity(path);
        if (targets.contains(identity)) return QCoreApplication::translate("GoplsPlugin", "Go edit targets the same file twice: %1").arg(path);
        targets.insert(identity);

        PreparedEdit edit;
        const auto buffer = lookup(path);
        if (buffer.readOnly) return QCoreApplication::translate("GoplsPlugin", "Cannot edit %1").arg(path);
        const auto version = identifier.value("version");
        if (!version.isUndefined() && !version.isNull() &&
            (buffer.version < 0 || version.toInt(-1) != buffer.version))
            return QCoreApplication::translate("GoplsPlugin", "The Go document version has changed: %1").arg(path);

        QString text;
        bool bom = false;
        edit.document = buffer.document;
        if (edit.document) {
            if (buffer.expectedRevision >= 0 && buffer.expectedRevision != edit.document->revision())
                return QCoreApplication::translate("GoplsPlugin", "The Go document version has changed: %1").arg(path);
            text = EditorUtil::sourceText(edit.document);
        } else {
            QFile file(target);
            if (!file.open(QIODevice::ReadOnly)) return QCoreApplication::translate("GoplsPlugin", "Cannot read %1: %2").arg(path, file.errorString());
            const QByteArray data = file.readAll();
            if (file.error() != QFileDevice::NoError) return QCoreApplication::translate("GoplsPlugin", "Cannot read %1: %2").arg(path, file.errorString());
            bom = data.startsWith("\xef\xbb\xbf");
            QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
            text = decoder.decode(data);
            if (decoder.hasError()) return QCoreApplication::translate("GoplsPlugin", "Go source is not valid UTF-8: %1").arg(path);
        }
        if (!parseTextEdits(text, change.value("edits").toArray(), edit.edits))
            return QCoreApplication::translate("GoplsPlugin", "Invalid Go edit range in %1").arg(path);
        if (edit.edits.isEmpty()) continue;

        if (!edit.document) {
            const auto newline = text.indexOf(u'\n');
            const bool crlf = newline > 0 && text.at(newline - 1) == u'\r';
            for (auto it = edit.edits.crbegin(); it != edit.edits.crend(); ++it) {
                QString replacement = it->text;
                if (crlf) replacement.replace("\r\n", "\n").replace("\n", "\r\n");
                text.replace(it->start, it->end - it->start, replacement);
            }
            QByteArray data = text.toUtf8();
            if (bom) data.prepend("\xef\xbb\xbf");

            // Stage all disk writes before changing any editor or target file.
            edit.file = std::make_unique<QSaveFile>(target);
            if (!info.isWritable() || !edit.file->open(QIODevice::WriteOnly))
                return QCoreApplication::translate("GoplsPlugin", "Cannot write %1").arg(path);
            if (edit.file->write(data) != data.size())
                return QCoreApplication::translate("GoplsPlugin", "Cannot write %1: %2").arg(path, edit.file->errorString());
        }
        prepared.push_back(std::move(edit));
    }

    int committed = 0;
    for (const auto &edit : prepared) {
        if (!edit.file) continue;
        if (!edit.file->commit()) {
            return QCoreApplication::translate("GoplsPlugin", "Could not save %1: %2. Files already saved: %3.")
                .arg(edit.file->fileName(), edit.file->errorString()).arg(committed);
        }
        ++committed;
    }
    for (const auto &edit : prepared) {
        if (!edit.document) continue;
        QTextCursor cursor(edit.document);
        cursor.beginEditBlock();
        for (auto it = edit.edits.crbegin(); it != edit.edits.crend(); ++it) {
            cursor.setPosition(it->start);
            cursor.setPosition(it->end, QTextCursor::KeepAnchor);
            cursor.insertText(it->text);
        }
        cursor.endEditBlock();
    }
    return {};
}
