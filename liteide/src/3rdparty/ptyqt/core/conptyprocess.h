#ifndef CONPTYPROCESS_H
#define CONPTYPROCESS_H

#include "iptyprocess.h"
#include <windows.h>
#include <process.h>
#include <QLibrary>
#include <QMutex>
#include <QIODevice>
#include <atomic>
#include <string>
#include <thread>
#include <vector>

//Taken from the RS5 Windows SDK, but redefined here in case we're targeting <= 17733
//Just for compile, ConPty doesn't work with Windows SDK < 17733
#ifndef PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE
#define PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE \
  ProcThreadAttributeValue(22, FALSE, TRUE, FALSE)

typedef VOID* HPCON;

#define TOO_OLD_WINSDK
#endif

template <typename T>
std::vector<T> vectorFromString(const std::basic_string<T> &str)
{
    return std::vector<T>(str.begin(), str.end());
}

//ConPTY available only on Windows 10 releazed after 1903 (19H1) Windows release
class WindowsContext
{
public:
    typedef HRESULT (*CreatePseudoConsolePtr)(
            COORD size,         // ConPty Dimensions
            HANDLE hInput,      // ConPty Input
            HANDLE hOutput,	    // ConPty Output
            DWORD dwFlags,      // ConPty Flags
            HPCON* phPC);       // ConPty Reference

    typedef HRESULT (*ResizePseudoConsolePtr)(HPCON hPC, COORD size);

    typedef VOID (*ClosePseudoConsolePtr)(HPCON hPC);

    WindowsContext()
        : createPseudoConsole(nullptr)
        , resizePseudoConsole(nullptr)
        , closePseudoConsole(nullptr)
    {

    }

    bool init()
    {
        //already initialized
        if (createPseudoConsole)
            return true;

        //try to load symbols from library
        //if it fails -> we can't use ConPty API
        HMODULE kernel32Handle = GetModuleHandleW(L"kernel32.dll");
        if (kernel32Handle == nullptr)
            kernel32Handle = LoadLibraryExW(L"kernel32.dll", nullptr, 0);

        if (kernel32Handle != nullptr)
        {
            createPseudoConsole = (CreatePseudoConsolePtr)GetProcAddress(kernel32Handle, "CreatePseudoConsole");
            resizePseudoConsole = (ResizePseudoConsolePtr)GetProcAddress(kernel32Handle, "ResizePseudoConsole");
            closePseudoConsole = (ClosePseudoConsolePtr)GetProcAddress(kernel32Handle, "ClosePseudoConsole");
            if (createPseudoConsole == nullptr || resizePseudoConsole == nullptr || closePseudoConsole == nullptr)
            {
                createPseudoConsole = nullptr;
                resizePseudoConsole = nullptr;
                closePseudoConsole = nullptr;
                m_lastError = QString("WindowsContext/ConPty error: %1").arg("Invalid on load API functions");
                return false;
            }
        }
        else
        {
            m_lastError = QString("WindowsContext/ConPty error: %1").arg("Unable to load kernel32");
            return false;
        }

        return true;
    }

    QString lastError()
    {
        return m_lastError;
    }

public:
    //vars
    CreatePseudoConsolePtr createPseudoConsole;
    ResizePseudoConsolePtr resizePseudoConsole;
    ClosePseudoConsolePtr closePseudoConsole;

private:
    QString m_lastError;
};

// A QIODevice used only as the readyRead notifier. The read thread appends
// data under a lock; the GUI thread drains it through ConPtyProcess::readAll().
class PtyBuffer : public QIODevice
{
    friend class ConPtyProcess;
    Q_OBJECT
public:
    explicit PtyBuffer(QObject *parent = nullptr) : QIODevice(parent) { }
    ~PtyBuffer() override { }

    qint64 readData(char *, qint64) override { return 0; }
    qint64 writeData(const char *, qint64) override { return 0; }

    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override
    {
        QMutexLocker locker(&m_mutex);
        return m_readBuffer.size();
    }
    qint64 size() const override
    {
        QMutexLocker locker(&m_mutex);
        return m_readBuffer.size();
    }

private:
    void appendData(const char *data, qint64 length)
    {
        QMutexLocker locker(&m_mutex);
        m_readBuffer.append(data, length);
    }

    QByteArray takeAll()
    {
        QMutexLocker locker(&m_mutex);
        QByteArray data;
        data.swap(m_readBuffer);
        return data;
    }

    mutable QMutex m_mutex;
    QByteArray m_readBuffer;
};

class ConPtyProcess : public IPtyProcess
{
    Q_OBJECT
public:
    ConPtyProcess();
    ~ConPtyProcess() override;

    bool startProcess(const QString &shellPath, const QStringList &arguments, const QString &workingDirectory, QStringList environment, qint16 cols, qint16 rows) override;
    bool resize(qint16 cols, qint16 rows) override;
    bool kill() override;
    PtyType type() override;
    QString dumpDebugInfo() override;
    QIODevice *notifier() override;
    QByteArray readAll() override;
    qint64 write(const QByteArray &byteArray) override;
    bool isAvailable() override;
    void moveToThread(QThread *targetThread) override;
    int processList() const override;
private:
    HRESULT createPseudoConsoleAndPipes(HPCON* phPC, HANDLE* phPipeIn, HANDLE* phPipeOut, qint16 cols, qint16 rows);
    HRESULT initializeStartupInfoAttachedToPseudoConsole(STARTUPINFOEX* pStartupInfo, HPCON hPC);
    void readLoop();
    void waitForProcess();
    void finishSession();

private:
    WindowsContext m_winContext;
    HPCON m_ptyHandler;
    HANDLE m_hPipeIn, m_hPipeOut;
    HANDLE m_hProcess;
    HANDLE m_stopEvent;

    std::thread m_reader;
    std::thread m_waiter;
    std::atomic_bool m_exitNotified;
    PtyBuffer m_buffer;
};

#endif // CONPTYPROCESS_H
