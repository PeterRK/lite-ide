#ifndef GOTOOLINSTALLER_H
#define GOTOOLINSTALLER_H

#include <QString>
#include <functional>

class QProcessEnvironment;

namespace LiteApi {
class IApplication;

QString goToolPath(IApplication *app, const QString &name);
void setGoToolPath(IApplication *app, const QString &name, const QString &path);
QString findGoTool(const QString &name, const QProcessEnvironment &environment, const QString &path = {});
void installGoTool(IApplication *app, const QString &name, const QString &package,
                   std::function<void()> installed = {}, const QString &module = {});
}

#endif
