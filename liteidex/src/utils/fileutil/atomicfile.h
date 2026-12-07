#ifndef LITEIDE_ATOMICFILE_H
#define LITEIDE_ATOMICFILE_H

#include <QSaveFile>

namespace FileUtil {

inline QString writeFileAtomically(const QString &path, const QByteArray &data)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        return file.errorString();
    }
    return {};
}

}

#endif
