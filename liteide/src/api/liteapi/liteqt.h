#ifndef LITEQT_H
#define LITEQT_H

#include <Qt>
#include <QString>
#include <QTextStream>
#include <QStringConverter>

#define qtKeepEmptyParts Qt::KeepEmptyParts
#define qtSkipEmptyParts Qt::SkipEmptyParts

inline void qtSetUtf8Encoding(QTextStream &stream)
{
    stream.setEncoding(QStringConverter::Utf8);
}


#endif // LITEQT_H
