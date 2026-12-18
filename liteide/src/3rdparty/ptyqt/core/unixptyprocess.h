#ifndef UNIXPTYPROCESS_H
#define UNIXPTYPROCESS_H

#include "iptyprocess.h"
#include <QProcess>
#include <QSocketNotifier>

class ShellProcess : public QProcess
{
    friend class UnixPtyProcess;
    Q_OBJECT
public:
    ShellProcess( )
        : QProcess( )
        , m_handleMaster(-1)
        , m_handleSlave(-1)
    {
        setProcessChannelMode(QProcess::SeparateChannels);
    }

    void emitReadyRead()
    {
        emit readyRead();
    }

private:
    void setupPtyChildProcess();
    int m_handleMaster, m_handleSlave;
    QString m_handleSlaveName;
};

class UnixPtyProcess : public IPtyProcess
{
    Q_OBJECT
public:
    UnixPtyProcess();
    virtual ~UnixPtyProcess();

    virtual bool startProcess(const QString &shellPath, const QStringList &arguments, const QString &workingDirectory, QStringList environment, qint16 cols, qint16 rows);
    virtual bool resize(qint16 cols, qint16 rows);
    virtual bool kill();
    virtual PtyType type();
    virtual QString dumpDebugInfo();
    virtual QIODevice *notifier();
    virtual QByteArray readAll();
    virtual qint64 write(const QByteArray &byteArray);
    virtual bool isAvailable();
    virtual int processList() const;
    void moveToThread(QThread *targetThread);
    QString getUnixProc() const;
private:
    void closePty();
    void readOutput();
    bool flushInput();
    void finished();

    ShellProcess m_shellProcess;
    QSocketNotifier *m_readMasterNotify = nullptr;
    QSocketNotifier *m_writeMasterNotify = nullptr;
    QByteArray m_shellReadBuffer;
    QByteArray m_pendingInput;
    QString m_shellName;
};

#endif // UNIXPTYPROCESS_H
