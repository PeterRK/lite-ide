#include "settingsfile.h"
#include "liteapp.h"
#include "liteapp_global.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryFile>

namespace {

bool writableFile(const QString &path)
{
    const QFileInfo info(path);
    return !info.exists() || (info.isFile() && info.isWritable());
}

bool canStoreLocally(const QString &directory)
{
#ifdef Q_OS_MACOS
    // Never modify the resources covered by an application bundle signature.
    if (QDir::cleanPath(directory).contains(".app/Contents/Resources/")) return false;
#endif
    if (!writableFile(directory + "/liteide.ini") || !writableFile(directory + "/global.ini"))
        return false;
    // QSettings also needs to create a lock and an atomic replacement in this directory.
    QDir parent(directory);
    while (!parent.exists()) {
        const QFileInfo entry(parent.absolutePath());
        if (entry.exists() || entry.isSymLink()) return false;
        const QString next = entry.absolutePath();
        if (next == parent.absolutePath()) return false;
        parent.setPath(next);
    }
    QTemporaryFile probe(parent.filePath(".liteide-XXXXXX"));
    return probe.open();
}

SettingsFile resolveSettings()
{
    const auto args = QCoreApplication::arguments();
    const QString dir = LiteApp::getResoucePath() + "/liteapp/config";
    QSettings global(dir + "/global.ini", QSettings::IniFormat);
    const bool local = !args.contains("--user-setting") &&
        (args.contains("--local-setting") || global.value(LITEIDE_STORELOCAL, false).toBool());
    SettingsFile result;
    result.reset = args.contains("--reset-setting");
    if (local && SettingsFile::portableAvailable()) {
        result.path = dir + "/liteide.ini";
        return result;
    }
    if (local) {
        result.warning = "Local settings are unavailable in this installation. Using user settings.";
        // A reset of a portable installation must not erase the user's other profile.
        result.reset = false;
    }

    QSettings user(QSettings::IniFormat, QSettings::UserScope, "liteide-y", "liteide");
    result.path = user.fileName();
    if (!result.reset && !QFileInfo::exists(result.path)) {
        QSettings legacy(QSettings::IniFormat, QSettings::UserScope, "liteide", "liteide");
        legacy.setFallbacksEnabled(false);
        if (QFileInfo::exists(legacy.fileName())) {
            const auto keys = legacy.allKeys();
            if (legacy.status() == QSettings::NoError) {
                for (const auto &key : keys) user.setValue(key, legacy.value(key));
                user.sync();
            }
            if (legacy.status() != QSettings::NoError || user.status() != QSettings::NoError)
                result.warning += " Could not migrate settings from " + legacy.fileName();
        }
    }
    return result;
}

} // namespace

const SettingsFile &SettingsFile::current()
{
    // Startup theme selection and every window must use the same file.
    static const SettingsFile file = resolveSettings();
    return file;
}

bool SettingsFile::portableAvailable()
{
    return canStoreLocally(LiteApp::getResoucePath() + "/liteapp/config");
}
