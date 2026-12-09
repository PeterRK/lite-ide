#include "environmentsettings.h"
#include "liteenvapi/liteenvapi.h"
#include <QRegularExpression>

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

bool isValidName(const QString &name)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    return pattern.match(name).hasMatch();
}

QList<Variable> definitions(LiteApi::IApplication *app)
{
    const auto *settings = app->settings();
    QList<Variable> variables;
    const auto rows = settings->value(LiteApi::ENVIRONMENT_VARIABLES).toList();
    for (const auto &row : rows) {
        const auto values = row.toMap();
        variables.append({values.value("name").toString(), values.value("value").toString(),
                          values.value("expand", true).toBool()});
    }
    return variables;
}

void save(LiteApi::IApplication *app, const QList<Variable> &variables)
{
    auto *settings = app->settings();
    QVariantList rows;
    for (const auto &variable : variables) {
        rows.append(QVariantMap{{"name", variable.name}, {"value", variable.value}, {"expand", variable.expand}});
    }
    settings->setValue(LiteApi::ENVIRONMENT_VARIABLES, rows);
}

} // namespace EnvironmentSettings
