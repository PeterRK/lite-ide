#include "assistantattachments.h"

#include "editorutil/checkdata.h"

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMimeData>
#include <QStringDecoder>
#include <QStyle>
#include <QTextBlock>
#include <QTextLayout>
#include <algorithm>

void AssistantPrompt::keyPressEvent(QKeyEvent *event)
{
    const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
    if (enter && (event->modifiers() & ~Qt::KeypadModifier) == Qt::ShiftModifier &&
        textCursor().block().layout()->preeditAreaText().isEmpty()) {
        event->accept();
        if (!event->isAutoRepeat()) emit sendRequested();
        return;
    }
    QPlainTextEdit::keyPressEvent(event);
}

bool AssistantPrompt::canInsertFromMimeData(const QMimeData *source) const
{
    return source->hasImage() || QPlainTextEdit::canInsertFromMimeData(source);
}

void AssistantPrompt::insertFromMimeData(const QMimeData *source)
{
    if (source->hasImage()) {
        emit imagePasted(qvariant_cast<QImage>(source->imageData()));
        return;
    }
    QPlainTextEdit::insertFromMimeData(source);
}

AssistantAttachments::AssistantAttachments(QWidget *parent) : QListWidget(parent)
{
    setObjectName("assistantAttachments");
    setFlow(QListView::LeftToRight);
    setWrapping(false);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    const int side = fontMetrics().height()*2;
    setIconSize(QSize(side, side));
    setFixedHeight(side + style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 10);
}

void AssistantAttachments::addEntry(const QString &label, const QIcon &icon, const QString &mime,
                                    const QVariant &content, const QString &tooltip)
{
    auto *entry = new QListWidgetItem(icon, label, this);
    entry->setData(Qt::UserRole, mime);
    entry->setData(Qt::UserRole+1, content);
    entry->setToolTip(tooltip);
    setCurrentItem(entry);
    scrollToItem(entry);
}

void AssistantAttachments::addImage(const QString &label, const QString &mime, const QByteArray &bytes, const QImage &thumbnail)
{
    addEntry(label, QIcon(QPixmap::fromImage(thumbnail)), mime, bytes, label);
}

AssistantAttachments::AddResult AssistantAttachments::addFile(const QString &path, const QString &workspace, bool supportsImages)
{
    const QFileInfo info(path);
    QFile file(path);
    if (!info.isFile() || !file.open(QIODevice::ReadOnly)) return ReadError;
    QImageReader reader(&file);
    reader.setDecideFormatFromContent(true);
    const QByteArray format = reader.format().toLower();
    if (format != "png" && format != "jpeg" && format != "webp") {
        // SVG and other text formats can still be attached as source.
        if (!file.seek(0)) return ReadError;
        const auto bytes = file.readAll();
        if (file.error() != QFileDevice::NoError) return ReadError;
        const auto encoding = QStringConverter::encodingForData(bytes).value_or(QStringConverter::Utf8);
        QStringDecoder decoder(encoding, QStringConverter::Flag::Stateless);
        const QString text = decoder(bytes);
        if (decoder.hasError() || bytes.startsWith("%PDF-") ||
            std::any_of(text.cbegin(), text.cend(), [](QChar c) { return IsBinaryCode(c.unicode()); }))
            return UnsupportedFile;
        const auto relative = QDir(workspace).relativeFilePath(info.absoluteFilePath());
        const bool inProject = !workspace.isEmpty() && !relative.startsWith("../") && !QDir::isAbsolutePath(relative);
        addEntry(inProject ? relative : info.fileName(), style()->standardIcon(QStyle::SP_FileIcon),
                 "text/plain", text, info.absoluteFilePath());
        return Added;
    }
    if (!supportsImages) return ImageUnsupported;
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.isValid()) reader.setScaledSize(size.scaled(iconSize()*2, Qt::KeepAspectRatio));
    const auto thumbnail = reader.read();
    if (thumbnail.isNull() || !file.seek(0)) return ReadError;
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) return ReadError;
    addImage(info.fileName(), "image/" + QString::fromLatin1(format), bytes, thumbnail);
    return Added;
}

bool AssistantAttachments::addScreenshot(const QImage &image, const QString &label)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) return false;
    addImage(label, "image/png", bytes, image.scaled(iconSize()*2, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    return true;
}

bool AssistantAttachments::isTextFile(int row) const
{
    return item(row)->data(Qt::UserRole).toString() == "text/plain";
}

bool AssistantAttachments::containsImages() const
{
    for (int row = 0; row < count(); ++row) {
        if (!isTextFile(row)) return true;
    }
    return false;
}

QJsonArray AssistantAttachments::inputs() const
{
    QJsonArray inputs;
    for (int i = 0; i < count(); ++i) {
        const auto *entry = item(i);
        if (isTextFile(i)) {
            const QString text = QStringLiteral("File: %1\n\n").arg(entry->text()) + entry->data(Qt::UserRole+1).toString();
            inputs.append(QJsonObject{{"type", "text"}, {"text", text}});
            continue;
        }
        const QString url = "data:" + entry->data(Qt::UserRole).toString() + ";base64,"
                + QString::fromLatin1(entry->data(Qt::UserRole+1).toByteArray().toBase64());
        inputs.append(QJsonObject{{"type", "image"}, {"url", url}});
    }
    return inputs;
}
