#pragma once

#include <QStringList>
#include <optional>

namespace GoPackages {

bool hasBuildOperands(const QStringList &arguments);
QString testPattern(const QString &helper, const QString &filePath, QString &error);

// Build/Test commands are delayed until go list identifies a runnable package
// or confirms that the selected test file participates in this configuration.
class Query
{
public:
    enum class Result { ListAgain, Ready, Excluded, Invalid, Missing, Ambiguous };
    static std::optional<Query> forRun(const QString &directory, const QStringList &flags,
                                       const QStringList &command);
    static Query forTest(const QString &path, const QStringList &flags, const QString &pattern);
    const QStringList &arguments() const { return m_arguments; }
    Result resolve(const QByteArray &output);

private:
    QString m_testFile;
    QStringList m_arguments;
    QStringList m_command;
    QStringList m_fallback;
};

} // namespace GoPackages
