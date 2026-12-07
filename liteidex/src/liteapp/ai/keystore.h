#pragma once

#include <QFuture>
#include <QString>

namespace AssistantKeyStore {
QFuture<QString> readAsync();
bool save(const QString &key);
}
