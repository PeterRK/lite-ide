#pragma once

#include <QJsonArray>
#include <QListWidget>
#include <QPlainTextEdit>

class AssistantPrompt : public QPlainTextEdit
{
    Q_OBJECT
signals:
    void imagePasted(const QImage &image);
    void sendRequested();
protected:
    void keyPressEvent(QKeyEvent *event) override;
    bool canInsertFromMimeData(const QMimeData *source) const override;
    void insertFromMimeData(const QMimeData *source) override;
};

class AssistantAttachments : public QListWidget
{
public:
    explicit AssistantAttachments(QWidget *parent = nullptr);
    enum AddResult { Added, ReadError, UnsupportedFile, ImageUnsupported };
    AddResult addFile(const QString &path, const QString &workspace, bool supportsImages);
    bool containsImages() const;
    bool isTextFile(int row) const;
    bool addScreenshot(const QImage &image, const QString &label);
    QJsonArray inputs() const;
private:
    void addEntry(const QString &label, const QIcon &icon, const QString &mime,
                  const QVariant &content, const QString &tooltip);
    void addImage(const QString &label, const QString &mime, const QByteArray &bytes, const QImage &thumbnail);
};
