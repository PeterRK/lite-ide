#ifndef GOPLSOPTIONFACTORY_H
#define GOPLSOPTIONFACTORY_H

#include "liteapi/liteapi.h"

class GoplsPlugin;

class GoplsOptionFactory : public LiteApi::IOptionFactory
{
    Q_OBJECT
public:
    explicit GoplsOptionFactory(LiteApi::IApplication *app, GoplsPlugin *plugin);
    QStringList mimeTypes() const;
    LiteApi::IOption *create(const QString &mimeType);
private:
    LiteApi::IApplication *m_liteApp;
    GoplsPlugin *m_plugin;
};

#endif // GOPLSOPTIONFACTORY_H
