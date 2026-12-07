#ifndef GOSYMBOLICON_H
#define GOSYMBOLICON_H

#include <QIcon>

enum class GoSymbolKind { Package, Type, Struct, Interface, Variable, Constant, Function, Method, Field };

inline QIcon goSymbolIcon(GoSymbolKind kind, bool exported = true)
{
    static constexpr const char *names[] = {
        "package", "type", "struct", "interface", "var", "const", "func", "type_method", "type_var"
    };
    QString path = QStringLiteral(":/gopls/images/") + QLatin1String(names[static_cast<int>(kind)]);
    if (!exported && kind != GoSymbolKind::Package) {
        path += QStringLiteral("_p");
    }
    return QIcon(path + QStringLiteral(".png"));
}

#endif
