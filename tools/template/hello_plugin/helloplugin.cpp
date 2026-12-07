#include "helloplugin.h"
#include <QtPlugin>

HelloPlugin::HelloPlugin()
{
}

bool HelloPlugin::load(LiteApi::IApplication *app)
{
    return true;
}
