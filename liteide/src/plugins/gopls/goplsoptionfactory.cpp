#include "goplsoption.h"
#include "goplsoptionfactory.h"
#include "gopls_global.h"
#include "goplsplugin.h"

GoplsOptionFactory::GoplsOptionFactory(LiteApi::IApplication *app, GoplsPlugin *plugin)
    : LiteApi::IOptionFactory(plugin), m_liteApp(app), m_plugin(plugin) {}

QStringList GoplsOptionFactory::mimeTypes() const { return QStringList() << OPTION_GOPLS; }

LiteApi::IOption *GoplsOptionFactory::create(const QString &mimeType)
{
    return mimeType == OPTION_GOPLS ? new GoplsOption(m_liteApp, m_plugin, this) : 0;
}
