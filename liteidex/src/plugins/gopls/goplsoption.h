#ifndef GOPLSOPTION_H
#define GOPLSOPTION_H

#include "liteapi/liteapi.h"

namespace Ui { class GoplsOption; }
class GoplsPlugin;

class GoplsOption : public LiteApi::IOption
{
    Q_OBJECT
public:
    explicit GoplsOption(LiteApi::IApplication *app, GoplsPlugin *plugin, QObject *parent);
    ~GoplsOption();
    QWidget *widget();
    QString name() const;
    QString mimeType() const;
    void load();
    void save();
private:
    void updateRecovery();

    LiteApi::IApplication *m_liteApp;
    GoplsPlugin *m_plugin;
    QWidget *m_widget;
    Ui::GoplsOption *ui;
};

#endif // GOPLSOPTION_H
