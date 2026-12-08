#pragma once

#include <QCoreApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QToolButton>

class QComboBox;
class QFrame;
class QLabel;
class QSlider;

// The model button and its popup share the composer's translation context.
class AssistantModelPicker : public QToolButton
{
    Q_DECLARE_TR_FUNCTIONS(AssistantPanel)
public:
    explicit AssistantModelPicker(QWidget *parent);
    QComboBox *modelBox() const { return m_models; }
    void configure(const QJsonObject &model, const QString &configuredEffort,
                   bool allowFast, const QString &configuredSpeed);
    void reset();
    void setNextTurn(bool nextTurn);
    void forgetEffort(const QString &model) { m_savedEfforts.remove(model); }
    QString effort() const;
    QString speedOverride() const;
    QSize minimumSizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
    void hideEvent(QHideEvent *event) override;
private:
    static QString effortLabel(const QString &id);
    void refreshSummary();
    void positionPopup();

    QFrame *m_popup;
    QComboBox *m_models;
    QToolButton *m_fast;
    QWidget *m_effortRow;
    QLabel *m_levelName;
    QSlider *m_slider;
    QJsonArray m_levels;
    QHash<QString, QString> m_savedEfforts;
    QString m_fastTier;
    bool m_speedChanged = false;
    bool m_nextTurn = false;
};
