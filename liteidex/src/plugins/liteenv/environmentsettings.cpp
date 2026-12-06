#include "environmentsettings.h"
#include "liteenvapi/liteenvapi.h"

namespace EnvironmentSettings {

bool isIdeVariable(const QString &name)
{
    return name.startsWith(QLatin1String("LITEIDE_"), Qt::CaseInsensitive);
}

bool namesMatch(const QString &first, const QString &second)
{
#ifdef Q_OS_WIN
    return first.compare(second, Qt::CaseInsensitive) == 0;
#else
    return first == second;
#endif
}

QList<Variable> fromLegacyText(const QString &text)
{
    QList<Variable> variables;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        const QString trimmed = line.trimmed();
        const qsizetype separator = trimmed.indexOf(QLatin1Char('='));
        if (separator > 0 && !trimmed.startsWith(QLatin1Char('#'))) {
            variables.append({trimmed.left(separator).trimmed(), trimmed.mid(separator + 1).trimmed()});
        }
    }
    return variables;
}

QList<Variable> definitions(LiteApi::IApplication *app)
{
    const auto *settings = app->settings();
    if (!settings->contains(LiteApi::ENVIRONMENT_VARIABLES)) {
        return fromLegacyText(settings->value(LEGACY_ENVIRONMENT).toString());
    }
    QList<Variable> variables;
    const auto rows = settings->value(LiteApi::ENVIRONMENT_VARIABLES).toList();
    for (const auto &row : rows) {
        const auto values = row.toMap();
        variables.append({values.value("name").toString(), values.value("value").toString(),
                          values.value("expand", true).toBool()});
    }
    return variables;
}

QList<Variable> editableDefinitions(LiteApi::IApplication *app)
{
    auto variables = definitions(app);
    if (!app->settings()->contains(LiteApi::ENVIRONMENT_VARIABLES)) {
        const auto overrides = LiteApi::legacyGoOverrides(app, LiteApi::getSysEnvironment(app));
        for (auto it = overrides.cbegin(); it != overrides.cend(); ++it) {
            // The old dedicated option fields passed literal strings to child processes.
            variables.append({it.key(), it.value(), false});
        }
    }
    return variables;
}

void save(LiteApi::IApplication *app, const QList<Variable> &variables)
{
    auto *settings = app->settings();
    if (!settings->contains(LiteApi::ENVIRONMENT_VARIABLES)) {
        const auto env = LiteApi::getSysEnvironment(app);
        const QString suffix = QStringLiteral("#use_custom_gopath");
        // Snapshot the old path combinations before the global GOPATH becomes an environment variable.
        for (const auto &key : settings->allKeys()) {
            if (!key.startsWith(QLatin1String("litebuild-custom/")) || !key.endsWith(suffix) ||
                !settings->value(key).toBool()) {
                continue;
            }
            const QString prefix = key.chopped(suffix.size());
            const QString overrideKey = prefix + QLatin1String("#gopathOverride");
            if (!settings->contains(overrideKey)) {
                settings->setValue(overrideKey, LiteApi::projectGopathOverride(app, prefix, env));
            }
        }
    }
    QVariantList rows;
    for (const auto &variable : variables) {
        rows.append(QVariantMap{{"name", variable.name}, {"value", variable.value}, {"expand", variable.expand}});
    }
    settings->setValue(LiteApi::ENVIRONMENT_VARIABLES, rows);
}

} // namespace EnvironmentSettings
