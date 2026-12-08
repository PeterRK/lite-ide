#include "textcodec.h"

#include <QRegularExpression>
#include <QtEndian>
#include <cstring>
#include <utility>

#ifdef Q_OS_WIN
#include <windows.h>
#include <icu.h>
#else
#include <cerrno>
#include <iconv.h>
#include <langinfo.h>
#endif

namespace {

#if Q_BYTE_ORDER == Q_LITTLE_ENDIAN
const QByteArray nativeUtf16("UTF-16LE");
#else
const QByteArray nativeUtf16("UTF-16BE");
#endif

#ifdef Q_OS_WIN
struct SystemIcu
{
    // Load only from the system directory. Older Windows builds expose the
    // conversion API through icuuc.dll.
    static HMODULE load()
    {
        auto module = LoadLibraryExW(L"icu.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return module ? module : LoadLibraryExW(L"icuuc.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    }

    template <typename Function>
    Function resolve(const char *name) const
    {
        return reinterpret_cast<Function>(module ? GetProcAddress(module, name) : nullptr);
    }

    HMODULE module = load();
    decltype(&ucnv_open) open = resolve<decltype(&ucnv_open)>("ucnv_open");
    decltype(&ucnv_close) close = resolve<decltype(&ucnv_close)>("ucnv_close");
    decltype(&ucnv_convertEx) convert = resolve<decltype(&ucnv_convertEx)>("ucnv_convertEx");
    decltype(&ucnv_setToUCallBack) setTo = resolve<decltype(&ucnv_setToUCallBack)>("ucnv_setToUCallBack");
    decltype(&ucnv_setFromUCallBack) setFrom = resolve<decltype(&ucnv_setFromUCallBack)>("ucnv_setFromUCallBack");
    UConverterToUCallback stopTo = resolve<UConverterToUCallback>("UCNV_TO_U_CALLBACK_STOP");
    UConverterFromUCallback stopFrom = resolve<UConverterFromUCallback>("UCNV_FROM_U_CALLBACK_STOP");
};

class NativeConversion
{
public:
    NativeConversion(const QByteArray &from, const QByteArray &to, bool replaceInvalid = false)
    {
        if (!m_api.open || !m_api.close || !m_api.convert) return;
        UErrorCode status = U_ZERO_ERROR;
        m_source = m_api.open(from.constData(), &status);
        m_target = m_api.open(to.constData(), &status);
        if (!replaceInvalid && U_SUCCESS(status)) {
            if (!m_api.setTo || !m_api.setFrom || !m_api.stopTo || !m_api.stopFrom) return;
            m_api.setTo(m_source, m_api.stopTo, nullptr, nullptr, nullptr, &status);
            m_api.setFrom(m_target, m_api.stopFrom, nullptr, nullptr, nullptr, &status);
        }
        m_valid = U_SUCCESS(status) && m_source && m_target;
    }

    ~NativeConversion()
    {
        if (m_source) m_api.close(m_source);
        if (m_target) m_api.close(m_target);
    }

    bool isValid() const { return m_valid; }

    bool convert(QByteArrayView data, bool final, QByteArray &result)
    {
        const char *input = data.isEmpty() ? "" : data.data();
        const char *end = input + data.size();
        UErrorCode status;
        do {
            char buffer[4096];
            char *output = buffer;
            status = U_ZERO_ERROR;
            m_api.convert(m_target, m_source, &output, buffer + sizeof(buffer),
                          &input, end, m_pivot, &m_pivotSource, &m_pivotTarget,
                          m_pivot + 256, false, final, &status);
            result.append(buffer, output - buffer);
        } while (status == U_BUFFER_OVERFLOW_ERROR);
        return U_SUCCESS(status);
    }

private:
    static const SystemIcu &api()
    {
        static const SystemIcu api;
        return api;
    }

    const SystemIcu &m_api = api();
    UConverter *m_source = nullptr;
    UConverter *m_target = nullptr;
    bool m_valid = false;
    UChar m_pivot[256];
    UChar *m_pivotSource = m_pivot;
    UChar *m_pivotTarget = m_pivot;
};
#else
class NativeConversion
{
public:
    NativeConversion(const QByteArray &from, const QByteArray &to, bool replaceInvalid = false)
        : m_handle(iconv_open(to.constData(), from.constData())), m_replaceInvalid(replaceInvalid)
    {}

    ~NativeConversion()
    {
        if (isValid()) iconv_close(m_handle);
    }

    bool isValid() const { return m_handle != reinterpret_cast<iconv_t>(-1); }

    bool convert(QByteArrayView data, bool final, QByteArray &result)
    {
        const QByteArray pending = std::exchange(m_pending, {});
        QByteArray joined;
        if (!pending.isEmpty()) {
            joined = pending;
            joined.append(data.data(), data.size());
            data = joined;
        }

        char *input = const_cast<char *>(data.data());
        size_t left = size_t(data.size());

        while (left || final) {
            char buffer[4096];
            char *output = buffer;
            size_t space = sizeof(buffer);
            const bool flush = left == 0;
            const size_t status = flush
                ? iconv(m_handle, nullptr, nullptr, &output, &space)
                : iconv(m_handle, &input, &left, &output, &space);
            const int error = errno;
            result.append(buffer, output - buffer);
            if (status != size_t(-1)) {
                if (status != 0 && !m_replaceInvalid) return false;
                if (flush) break;
            } else if (error == E2BIG) {
                continue;
            } else if (error == EINVAL && !final) {
                m_pending = QByteArray(input, qsizetype(left));
                break;
            } else if (error == EILSEQ && m_replaceInvalid && left) {
                const char16_t replacement = u'\ufffd';
                result.append(reinterpret_cast<const char *>(&replacement), sizeof(replacement));
                ++input;
                --left;
            } else {
                return false;
            }
        }
        return true;
    }

private:
    iconv_t m_handle;
    bool m_replaceInvalid;
    QByteArray m_pending;
};
#endif

QString fromNativeUtf16(const QByteArray &data)
{
    QString result(data.size() / qsizetype(sizeof(QChar)), Qt::Uninitialized);
    if (!result.isEmpty()) {
        std::memcpy(result.data(), data.constData(), size_t(result.size()) * sizeof(QChar));
    }
    return result;
}

bool isSystemEncoding(QStringView name)
{
    return name.compare(u"System", Qt::CaseInsensitive) == 0;
}

}

QString TextCodec::name(QStringView encoding)
{
    const QByteArray label = encoding.trimmed().toLatin1();
    if (label.isEmpty()) return {};
    if (isSystemEncoding(encoding)) return QStringLiteral("System");
    const QStringDecoder decoder(label.constData());
    if (decoder.isValid()) return QString::fromLatin1(decoder.name());
    if (NativeConversion(label, nativeUtf16).isValid() && NativeConversion(nativeUtf16, label).isValid())
        return QString::fromLatin1(label);
    return {};
}

QString TextCodec::htmlEncoding(QByteArrayView data)
{
    static const QRegularExpression charset(
        QStringLiteral(R"(<meta\b[^>]*?\bcharset\s*=\s*['"]?\s*([a-z0-9_:.-]+))"),
        QRegularExpression::CaseInsensitiveOption);
    const QString header = QString::fromLatin1(data.first(qMin(data.size(), qsizetype(1024))));
    const QString declared = name(charset.match(header).capturedView(1));
    return declared.isEmpty() ? QStringLiteral("UTF-8") : declared;
}

QString TextCodec::streamEncoding(QStringView requested)
{
    const QString encoding = name(requested);
    if (!encoding.isEmpty()) return encoding;
#ifndef Q_OS_WIN
    const QString locale = name(QString::fromLatin1(nl_langinfo(CODESET)));
    if (!locale.isEmpty()) return locale;
#endif
    return QStringLiteral("System");
}

bool TextCodec::decode(QStringView encoding, QByteArrayView data, QString &text)
{
    const auto label = encoding.toLatin1();
    if (!QStringConverter::encodingForName(label.constData())) {
        NativeConversion native(label, nativeUtf16);
        if (native.isValid()) {
            QByteArray unicode;
            const bool ok = native.convert(data, true, unicode);
            text = fromNativeUtf16(unicode);
            return ok;
        }
    }
    auto decoder = isSystemEncoding(encoding)
        ? QStringDecoder(QStringConverter::System, QStringConverter::Flag::Stateless)
        : QStringDecoder(label.constData(), QStringConverter::Flag::Stateless);
    if (!decoder.isValid()) return false;
    text = decoder(data);
    return !decoder.hasError();
}

bool TextCodec::encode(QStringView encoding, QStringView text, QByteArray &data)
{
    const auto label = encoding.toLatin1();
    const auto builtin = QStringConverter::encodingForName(label.constData());
    if (builtin && *builtin >= QStringConverter::Utf8 && *builtin <= QStringConverter::Utf32BE) {
        if (!text.isValidUtf16()) return false;
        auto flags = QStringConverter::Flags(QStringConverter::Flag::Stateless);
        if (*builtin != QStringConverter::Utf8) flags |= QStringConverter::Flag::WriteBom;
        QStringEncoder encoder(*builtin, flags);
        data = encoder(text);
        return !encoder.hasError();
    }
    if (!builtin) {
        NativeConversion native(nativeUtf16, label);
        if (native.isValid()) {
            data.clear();
            const QByteArrayView unicode(reinterpret_cast<const char *>(text.data()),
                                         text.size() * qsizetype(sizeof(QChar)));
            return native.convert(unicode, true, data);
        }
    }
    const auto flags = QStringConverter::Flag::Stateless;
    auto encoder = isSystemEncoding(encoding)
        ? QStringEncoder(QStringConverter::System, flags)
        : QStringEncoder(label.constData(), flags);
    if (!encoder.isValid()) return false;
    data = encoder(text);
    if (encoder.hasError()) return false;

    // Some converters substitute unrepresentable characters without setting
    // an error. Reject lossy output before it can replace the original file.
    const auto decoderFlags = flags | QStringConverter::Flag::ConvertInitialBom;
    auto decoder = isSystemEncoding(encoding)
        ? QStringDecoder(QStringConverter::System, decoderFlags)
        : QStringDecoder(label.constData(), decoderFlags);
    const QString decoded = decoder(data);
    return !decoder.hasError() && decoded == text;
}

class TextCodec::Decoder::NativeDecoder : public NativeConversion
{
public:
    explicit NativeDecoder(const QByteArray &encoding) : NativeConversion(encoding, nativeUtf16, true) {}
};

TextCodec::Decoder::Decoder(QStringView encoding)
{
    const auto label = encoding.toLatin1();
    if (!QStringConverter::encodingForName(label.constData()) && !isSystemEncoding(encoding)) {
        auto native = std::make_unique<NativeDecoder>(label);
        if (native->isValid()) {
            m_native = std::move(native);
            return;
        }
    }
    m_decoder = isSystemEncoding(encoding) ? QtDecoder(QStringConverter::System) : QtDecoder(label.constData());
    if (!m_decoder.isValid()) m_decoder = QtDecoder(QStringConverter::System);
}

TextCodec::Decoder::~Decoder() = default;

QString TextCodec::Decoder::decode(QByteArrayView data)
{
    if (!m_native) return m_decoder(data);
    QByteArray unicode;
    m_native->convert(data, false, unicode);
    return fromNativeUtf16(unicode);
}

QString TextCodec::Decoder::finish()
{
    if (!m_native) return m_decoder.needsMoreData() ? QString(QChar::ReplacementCharacter) : QString();
    QByteArray unicode;
    const bool valid = m_native->convert({}, true, unicode);
    QString text = fromNativeUtf16(unicode);
    if (!valid) text.append(QChar::ReplacementCharacter);
    return text;
}
