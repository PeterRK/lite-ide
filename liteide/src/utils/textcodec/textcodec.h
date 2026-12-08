#ifndef TEXTCODEC_H
#define TEXTCODEC_H

#include <QByteArray>
#include <QStringConverter>
#include <QStringView>
#include <memory>

namespace TextCodec {

QString name(QStringView encoding);
QString htmlEncoding(QByteArrayView data);
QString streamEncoding(QStringView requested);
bool decode(QStringView encoding, QByteArrayView data, QString &text);
bool encode(QStringView encoding, QStringView text, QByteArray &data);

class Decoder
{
public:
    explicit Decoder(QStringView encoding);
    ~Decoder();
    QString decode(QByteArrayView data);
    QString finish();

private:
    class QtDecoder : public QStringDecoder
    {
    public:
        using QStringDecoder::QStringDecoder;
        bool needsMoreData() const { return state.remainingChars != 0; }
    };
    class NativeDecoder;
    QtDecoder m_decoder;
    std::unique_ptr<NativeDecoder> m_native;
};

}

#endif
