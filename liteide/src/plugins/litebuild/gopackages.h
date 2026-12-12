#pragma once

#include <QStringList>
#include <optional>

namespace GoPackages {

struct BuildArguments
{
    QStringList packageFlags;
    QStringList operands;
    QString output;
    QString directory;
    QStringList arguments;
    bool executableMode = true;

    static std::optional<BuildArguments> parse(const QStringList &arguments);
    bool singlePackage() const;
};

QString testPattern(const QString &helper, const QString &filePath, QString &error);

// Build/Test commands are delayed until go list identifies a runnable package
// or confirms that the selected test file participates in this configuration.
class Query
{
public:
    enum class Result { ListAgain, Ready, Excluded, Invalid, Missing, Ambiguous };
    static Query forBuild(const BuildArguments &flags, const QStringList &command, const QString &target);
    static std::optional<Query> forRun(const QString &directory, const BuildArguments &flags,
                                       const QStringList &command);
    static Query forTest(const QString &path, const QStringList &flags, const QString &pattern);
    const QStringList &arguments() const { return m_arguments; }
    QString buildTarget() const { return m_buildTarget; }
    Result resolve(const QByteArray &output);

private:
    QString m_buildTarget;
    QString m_testFile;
    QStringList m_arguments;
    QStringList m_command;
    QStringList m_fallback;
};

} // namespace GoPackages
