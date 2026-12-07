#include "keystore.h"

#include <QPromise>
#include <QThreadPool>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <wincred.h>
#elif defined(Q_OS_MACOS)
#include <Security/Security.h>
#else
#include <QProcess>
#include <QStandardPaths>
#endif

namespace AssistantKeyStore {

#ifdef Q_OS_WIN
static wchar_t target[] = L"LiteIDE/DeepSeek";
static QString read()
{
    PCREDENTIALW data = nullptr;
    if (!CredReadW(target, CRED_TYPE_GENERIC, 0, &data))
        return {};
    const QString key = QString::fromUtf8(reinterpret_cast<const char *>(data->CredentialBlob), data->CredentialBlobSize);
    CredFree(data);
    return key;
}

bool save(const QString &key)
{
    auto bytes = key.toUtf8();
    CREDENTIALW data{};
    data.Type = CRED_TYPE_GENERIC;
    data.TargetName = target;
    data.Persist = CRED_PERSIST_LOCAL_MACHINE;
    data.CredentialBlob = reinterpret_cast<BYTE *>(bytes.data());
    data.CredentialBlobSize = static_cast<DWORD>(bytes.size());
    return CredWriteW(&data, 0);
}
#elif defined(Q_OS_MACOS)
static const char service[] = "LiteIDE";
static const char account[] = "DeepSeek";
static QString read()
{
    UInt32 length = 0;
    void *bytes = nullptr;
    if (SecKeychainFindGenericPassword(nullptr, sizeof(service)-1, service, sizeof(account)-1, account,
                                       &length, &bytes, nullptr) != errSecSuccess)
        return {};
    const QString key = QString::fromUtf8(static_cast<const char *>(bytes), length);
    SecKeychainItemFreeContent(nullptr, bytes);
    return key;
}

bool save(const QString &key)
{
    auto bytes = key.toUtf8();
    SecKeychainItemRef item = nullptr;
    if (SecKeychainFindGenericPassword(nullptr, sizeof(service)-1, service, sizeof(account)-1, account,
                                       nullptr, nullptr, &item) == errSecSuccess) {
        const auto result = SecKeychainItemModifyAttributesAndData(item, nullptr, bytes.size(), bytes.constData());
        CFRelease(item);
        return result == errSecSuccess;
    }
    return SecKeychainAddGenericPassword(nullptr, sizeof(service)-1, service, sizeof(account)-1, account,
                                         bytes.size(), bytes.constData(), nullptr) == errSecSuccess;
}
#else
static bool secretTool(QStringList arguments, const QByteArray &input, QByteArray *output)
{
    const auto tool = QStandardPaths::findExecutable("secret-tool");
    if (tool.isEmpty())
        return false;
    QProcess process;
    arguments << "application" << "LiteIDE" << "provider" << "DeepSeek";
    process.start(tool, arguments);
    if (!process.waitForStarted(1000))
        return false;
    if (!input.isEmpty())
        process.write(input);
    process.closeWriteChannel();
    if (!process.waitForFinished(3000) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return false;
    if (output)
        *output = process.readAllStandardOutput().trimmed();
    return true;
}

static QString read()
{
    QByteArray key;
    secretTool({"lookup"}, {}, &key);
    return QString::fromUtf8(key);
}

bool save(const QString &key)
{
    return secretTool({"store", "--label=LiteIDE DeepSeek API"}, key.toUtf8(), nullptr);
}
#endif

QFuture<QString> readAsync()
{
    QPromise<QString> promise;
    auto future = promise.future();
    QThreadPool::globalInstance()->start([promise = std::move(promise)]() mutable {
        promise.start();
        if (!promise.isCanceled()) promise.addResult(read());
        promise.finish();
    });
    return future;
}
}
