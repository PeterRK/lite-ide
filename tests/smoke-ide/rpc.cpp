#include "qjsonrpc/src/qjsonrpcservice.h"
#include "qjsonrpc/src/qjsonrpcserviceprovider.h"

class TestService : public QJsonRpcService
{
    Q_OBJECT
public:
    using QJsonRpcService::dispatch;
public slots:
    int increment(int value) { return value + 1; }
    QJsonObject echo(QJsonObject value) { return value; }
};

class TestProvider : public QJsonRpcServiceProvider {};

QByteArray verifyRpc()
{
    TestProvider provider;
    TestService service;
    if (!provider.addService(&service)) return "Could not register the RPC fixture";
    const auto check = [&](const QJsonRpcMessage &request, int code) {
        const auto response = QJsonRpcMessage::fromJson(service.dispatch(request).toJson());
        return response.type() == QJsonRpcMessage::Error && response.id() == request.id() &&
               response.errorCode() == code && !response.errorMessage().isEmpty();
    };
    if (!check(QJsonRpcMessage::createRequest("missing"), QJsonRpc::MethodNotFound) ||
        !check(QJsonRpcMessage::createRequest("increment", QJsonArray{"bad"}), QJsonRpc::InvalidParams))
        return "RPC dispatch lost an error code or request ID";

    const auto request = QJsonRpcMessage::createRequest("increment", QJsonObject{{"value", 41}});
    const QJsonObject object{{"value", 123}};
    const auto echo = QJsonRpcMessage::createRequest("echo", QJsonArray{object});
    if (service.dispatch(request).result().toInt() != 42 || service.dispatch(echo).result().toObject() != object)
        return "RPC dispatch did not convert typed parameters or the return value";
    return {};
}

#include "rpc.moc"
