#pragma once

#include <QString>

namespace AssistantKeyStore {
QString read();
bool save(const QString &key);
}
