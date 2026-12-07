#ifndef GOTOOLCHAINQUERY_H
#define GOTOOLCHAINQUERY_H

#include <QProcess>
#include <functional>

namespace LiteApi {

class IApplication;

class GoToolchainQuery final : public QObject
{
public:
    using Resolved = std::function<void(const QProcessEnvironment &)>;

    // A false return means the supplied environment needs no query.
    bool start(IApplication *app, const QString &directory, const QProcessEnvironment &environment,
               Resolved resolved);
    void cancel();
    bool isRunning() const { return m_process != nullptr; }

private:
    QProcess *m_process = nullptr;
};

}

#endif
