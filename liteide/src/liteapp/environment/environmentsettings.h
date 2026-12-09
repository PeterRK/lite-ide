#ifndef ENVIRONMENTSETTINGS_H
#define ENVIRONMENTSETTINGS_H

#include <QList>
#include <QString>

namespace LiteApi {
class IApplication;
}

namespace EnvironmentSettings {

struct Variable {
    QString name;
    QString value;
    bool expand = true;
};

bool isIdeVariable(const QString &name);
bool namesMatch(const QString &first, const QString &second);
bool isValidName(const QString &name);
QList<Variable> definitions(LiteApi::IApplication *app);
void save(LiteApi::IApplication *app, const QList<Variable> &variables);

} // namespace EnvironmentSettings

#endif // ENVIRONMENTSETTINGS_H
