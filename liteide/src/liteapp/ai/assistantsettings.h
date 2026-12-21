#pragma once

#include "liteapi/liteapi.h"

class AssistantPanel;
class AssistantSettings : public LiteApi::IOptionFactory
{
    Q_OBJECT
public:
    explicit AssistantSettings(LiteApi::IApplication *app);
    QStringList mimeTypes() const override { return {"option/assistant", "appearance/assistantfont"}; }
    LiteApi::IOption *create(const QString &) override;
    static QString findCodex(const QString &path);
    QString program() const;
    QString providerOverride() const;
    void setProviderOverride(const QString &provider);
    QString explicitApiKey() const;
    QFont chatFont() const;
    void detect(bool changedKey = false);
    LiteApi::IApplication *app;
    QString sessionKey;
private:
    bool m_loaded = false;
    QWidget *m_container = nullptr;
    QAction *m_action = nullptr;
    AssistantPanel *m_panel = nullptr;
};
