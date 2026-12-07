#include "gotoolchainquery.h"
#include "liteenvapi.h"

#include <QTimer>
#include <utility>

namespace LiteApi {

bool GoToolchainQuery::start(IApplication *app, const QString &directory,
                             const QProcessEnvironment &environment, Resolved resolved)
{
    cancel();
    const auto go = goToolchainQueryExecutable(app, environment);
    if (go.isEmpty()) return false;

    auto *process = new QProcess(this);
    m_process = process;
    auto queryEnvironment = environment;
    // Let Go choose the SDK for this directory before setting GOROOT.
    queryEnvironment.remove("GOROOT");
    process->setProcessEnvironment(queryEnvironment);
    process->setWorkingDirectory(directory);

    const auto complete = [this, process, environment, resolved = std::move(resolved)](bool success) {
        process->deleteLater();
        if (m_process != process) return;
        m_process = nullptr;
        auto result = environment;
        if (success) {
            const auto goroot = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
            if (!goroot.isEmpty()) result.insert("GOROOT", goroot);
        }
        resolved(result);
    };
    connect(process, &QProcess::finished, this, [complete](int code, QProcess::ExitStatus status) {
        complete(code == 0 && status == QProcess::NormalExit);
    });
    connect(process, &QProcess::errorOccurred, this, [complete](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) complete(false);
    });
    connect(process, &QProcess::started, this, [this, process] {
        if (process != m_process) process->kill();
    });
    QTimer::singleShot(3000, process, &QProcess::kill);
    process->start(go, {"env", "GOROOT"});
    return true;
}

void GoToolchainQuery::cancel()
{
    if (auto *process = std::exchange(m_process, nullptr)) process->kill();
}

}
