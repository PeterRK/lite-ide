#pragma once

#include <QString>

struct SettingsFile
{
    QString path;
    QString warning;
    bool reset = false;
    static bool portableAvailable();

    static const SettingsFile &current();
};
