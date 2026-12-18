#include "conptyprocess.h"
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <algorithm>
#include <system_error>
#include <vector>

namespace {

// Quote one argument with the CommandLineToArgvW / MSVC runtime rules.
std::wstring quoteWindowsArgument(const std::wstring &argument)
{
    if (argument.empty()) return L"\"\"";
    if (argument.find_first_of(L" \t\n\v\"") == std::wstring::npos) return argument;

    std::wstring quoted(1, L'"');
    size_t backslashes = 0;
    for (wchar_t character : argument) {
        if (character == L'\\') {
            ++backslashes;
        } else if (character == L'"') {
            quoted.append(backslashes * 2 + 1, L'\\');
            quoted.push_back(L'"');
            backslashes = 0;
        } else {
            quoted.append(backslashes, L'\\');
            backslashes = 0;
            quoted.push_back(character);
        }
    }
    quoted.append(backslashes * 2, L'\\');
    quoted.push_back(L'"');
    return quoted;
}

std::wstring buildCommandLine(const QString &program, const QStringList &arguments)
{
    std::wstring commandLine = quoteWindowsArgument(QDir::toNativeSeparators(program).toStdWString());
    for (const QString &argument : arguments) {
        commandLine.push_back(L' ');
        commandLine += quoteWindowsArgument(argument.toStdWString());
    }
    return commandLine;
}

std::wstring buildEnvironmentBlock(const QStringList &environment)
{
    QStringList entries;
    for (const QString &entry : environment) {
        if (entry.contains(QLatin1Char('='))) entries.append(entry);
    }
    std::sort(entries.begin(), entries.end(), [](const QString &left, const QString &right) {
        return QString::compare(left, right, Qt::CaseInsensitive) < 0;
    });

    std::wstring block;
    for (const QString &entry : entries) {
        block += entry.toStdWString();
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}

} // namespace

HRESULT ConPtyProcess::createPseudoConsoleAndPipes(HPCON* phPC, HANDLE* phPipeIn, HANDLE* phPipeOut, qint16 cols, qint16 rows)
{
    HANDLE hPipePTYIn{ INVALID_HANDLE_VALUE };
    HANDLE hPipePTYOut{ INVALID_HANDLE_VALUE };
    HANDLE hPipeIn{ INVALID_HANDLE_VALUE };
    HANDLE hPipeOut{ INVALID_HANDLE_VALUE };

    // CreatePipe gives us the pipe ends in this order:
    //   hPipeIn  <- conhost writes here, LiteIDE reads it as the terminal output.
    //   hPipeOut -> LiteIDE writes keyboard input here, conhost reads it as the terminal input.
    if (!CreatePipe(&hPipeIn, &hPipePTYOut, nullptr, 0)) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    if (!CreatePipe(&hPipePTYIn, &hPipeOut, nullptr, 0)) {
        const DWORD error = GetLastError();
        CloseHandle(hPipeIn);
        CloseHandle(hPipePTYOut);
        return HRESULT_FROM_WIN32(error);
    }

    const HRESULT hr = m_winContext.createPseudoConsole({cols, rows}, hPipePTYIn, hPipePTYOut, 0, phPC);
    // The pseudoconsole owns its duplicates of these ends after the call.
    CloseHandle(hPipePTYIn);
    CloseHandle(hPipePTYOut);
    if (FAILED(hr)) {
        CloseHandle(hPipeIn);
        CloseHandle(hPipeOut);
        return hr;
    }

    *phPipeIn = hPipeIn;
    *phPipeOut = hPipeOut;
    return S_OK;
}

// Initializes the startup info struct and attaches the pseudoconsole to it.
// The caller owns lpAttributeList and must delete/free it after CreateProcess.
HRESULT ConPtyProcess::initializeStartupInfoAttachedToPseudoConsole(STARTUPINFOEX* pStartupInfo, HPCON hPC)
{
    if (!pStartupInfo) return E_INVALIDARG;

    pStartupInfo->StartupInfo.cb = sizeof(STARTUPINFOEX);
    // Windows Terminal's ConPTY host sets this flag even though the standard
    // handles are populated by the pseudoconsole attribute. Some shells
    // (notably PowerShell 7) do not process input pipes reliably without it.
    pStartupInfo->StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    SIZE_T attrListSize{};
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attrListSize);
    if (attrListSize == 0) return HRESULT_FROM_WIN32(GetLastError());

    pStartupInfo->lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(malloc(attrListSize));
    if (!pStartupInfo->lpAttributeList) return E_OUTOFMEMORY;

    if (!InitializeProcThreadAttributeList(pStartupInfo->lpAttributeList, 1, 0, &attrListSize)) {
        const DWORD error = GetLastError();
        free(pStartupInfo->lpAttributeList);
        pStartupInfo->lpAttributeList = nullptr;
        return HRESULT_FROM_WIN32(error);
    }

    if (!UpdateProcThreadAttribute(pStartupInfo->lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
                                   hPC, sizeof(HPCON), nullptr, nullptr)) {
        const DWORD error = GetLastError();
        DeleteProcThreadAttributeList(pStartupInfo->lpAttributeList);
        free(pStartupInfo->lpAttributeList);
        pStartupInfo->lpAttributeList = nullptr;
        return HRESULT_FROM_WIN32(error);
    }
    return S_OK;
}

ConPtyProcess::ConPtyProcess()
    : IPtyProcess()
    , m_ptyHandler { nullptr }
    , m_hPipeIn { INVALID_HANDLE_VALUE }
    , m_hPipeOut { INVALID_HANDLE_VALUE }
    , m_hProcess { nullptr }
    , m_stopEvent { nullptr }
    , m_exitNotified { false }
{
}

ConPtyProcess::~ConPtyProcess()
{
    kill();
}

bool ConPtyProcess::startProcess(const QString &shellPath, const QStringList &arguments,
                                 const QString &workingDirectory, QStringList environment,
                                 qint16 cols, qint16 rows)
{
    if (!isAvailable()) {
        m_lastError = m_winContext.lastError();
        return false;
    }

    if (m_ptyHandler != nullptr || m_reader.joinable()) {
        m_lastError = QStringLiteral("ConPty Error: terminal is already running");
        return false;
    }

    const QFileInfo shellInfo(shellPath);
    if (shellInfo.isRelative() || !shellInfo.isFile()) {
        m_lastError = QStringLiteral("ConPty Error: shell file path must be absolute");
        return false;
    }

    m_shellPath = shellPath;
    m_size = QPair<qint16, qint16>(cols, rows);

    const std::wstring application = QDir::toNativeSeparators(shellInfo.absoluteFilePath()).toStdWString();
    std::wstring commandLine = buildCommandLine(shellInfo.absoluteFilePath(), arguments);
    const std::wstring envBlock = buildEnvironmentBlock(environment);
    const QString working = workingDirectory.isEmpty() ? QDir::homePath() : workingDirectory;
    const std::wstring workingDir = QDir::toNativeSeparators(working).toStdWString();

    HRESULT hr = createPseudoConsoleAndPipes(&m_ptyHandler, &m_hPipeIn, &m_hPipeOut, cols, rows);
    if (FAILED(hr)) {
        m_lastError = QStringLiteral("ConPty Error: CreatePseudoConsoleAndPipes failed (0x%1)")
                          .arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
        m_ptyHandler = nullptr;
        return false;
    }

    STARTUPINFOEX startupInfo{};
    hr = initializeStartupInfoAttachedToPseudoConsole(&startupInfo, m_ptyHandler);
    if (FAILED(hr)) {
        m_lastError = QStringLiteral("ConPty Error: InitializeStartupInfo failed (0x%1)")
                          .arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
        kill();
        return false;
    }

    const DWORD creationFlags = EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT;
    PROCESS_INFORMATION processInfo{};
    const BOOL created = CreateProcessW(application.c_str(), commandLine.data(), nullptr, nullptr, FALSE,
                                        creationFlags, const_cast<wchar_t *>(envBlock.data()),
                                        workingDir.empty() ? nullptr : workingDir.c_str(),
                                        &startupInfo.StartupInfo, &processInfo);

    DeleteProcThreadAttributeList(startupInfo.lpAttributeList);
    free(startupInfo.lpAttributeList);
    startupInfo.lpAttributeList = nullptr;

    if (!created) {
        const DWORD error = GetLastError();
        m_lastError = QStringLiteral("ConPty Error: Cannot create process (%1)").arg(error);
        kill();
        return false;
    }

    CloseHandle(processInfo.hThread);
    m_hProcess = processInfo.hProcess;
    m_pid = processInfo.dwProcessId;
    m_exitNotified.store(false);
    m_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!m_stopEvent) {
        m_lastError = QStringLiteral("ConPty Error: Cannot create process wait event (%1)").arg(GetLastError());
        kill();
        return false;
    }

    try {
        m_waiter = std::thread(&ConPtyProcess::waitForProcess, this);
        m_reader = std::thread(&ConPtyProcess::readLoop, this);
    } catch (const std::system_error &error) {
        m_lastError = QStringLiteral("ConPty Error: Cannot start reader thread: %1")
                          .arg(QString::fromUtf8(error.what()));
        kill();
        return false;
    }

    emit started();
    return true;
}

void ConPtyProcess::readLoop()
{
    char buffer[4096];
    for (;;) {
        DWORD bytesRead = 0;
        const BOOL read = ReadFile(m_hPipeIn, buffer, sizeof(buffer), &bytesRead, nullptr);
        if (bytesRead > 0) {
            m_buffer.appendData(buffer, static_cast<qint64>(bytesRead));
            QMetaObject::invokeMethod(this, [this] { emit m_buffer.readyRead(); }, Qt::QueuedConnection);
        }
        if (!read || bytesRead == 0) break;
    }

    // The output pipe closed. Let the GUI thread perform teardown and emit
    // exactly one exit notification, whether the shell or a kill caused it.
    QMetaObject::invokeMethod(this, [this] { finishSession(); }, Qt::QueuedConnection);
}

void ConPtyProcess::waitForProcess()
{
    const HANDLE waits[] = {m_hProcess, m_stopEvent};
    const DWORD result = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
    if (result == WAIT_OBJECT_0) {
        // The shell exited on its own. A pseudoconsole can keep its output
        // pipe open after its client is gone, so close it from the GUI thread
        // to wake the blocked reader and let the terminal tab close.
        QMetaObject::invokeMethod(this, [this] { finishSession(); }, Qt::QueuedConnection);
    }
}

void ConPtyProcess::finishSession()
{
    if (m_exitNotified.exchange(true)) return;

    if (m_ptyHandler != nullptr) {
        m_winContext.closePseudoConsole(m_ptyHandler);
        m_ptyHandler = nullptr;
    }
    if (m_stopEvent != nullptr) SetEvent(m_stopEvent);

    if (m_reader.joinable() && m_reader.get_id() != std::this_thread::get_id()) {
        CancelSynchronousIo(reinterpret_cast<HANDLE>(m_reader.native_handle()));
        m_reader.join();
    }
    if (m_waiter.joinable() && m_waiter.get_id() != std::this_thread::get_id()) {
        m_waiter.join();
    }
    emit exited();
}

bool ConPtyProcess::resize(qint16 cols, qint16 rows)
{
    if (m_ptyHandler == nullptr) {
        return false;
    }
    if (FAILED(m_winContext.resizePseudoConsole(m_ptyHandler, {cols, rows}))) {
        return false;
    }
    m_size = QPair<qint16, qint16>(cols, rows);
    return true;
}

bool ConPtyProcess::kill()
{
    const bool wasRunning = m_ptyHandler != nullptr || m_reader.joinable() || m_waiter.joinable() ||
                            m_hPipeIn != INVALID_HANDLE_VALUE || m_hPipeOut != INVALID_HANDLE_VALUE ||
                            m_hProcess != nullptr || m_stopEvent != nullptr;
    if (!wasRunning) return false;

    // Suppress the queued exited signal for a terminal we are tearing down.
    m_exitNotified.store(true);

    if (m_ptyHandler != nullptr) {
        m_winContext.closePseudoConsole(m_ptyHandler);
        m_ptyHandler = nullptr;
    }
    if (m_stopEvent != nullptr) SetEvent(m_stopEvent);

    if (m_reader.joinable()) {
        if (m_reader.get_id() != std::this_thread::get_id()) {
            // Closing the pseudoconsole normally makes ReadFile return EOF.
            // Cancel a still-blocked synchronous read so joining is bounded.
            CancelSynchronousIo(reinterpret_cast<HANDLE>(m_reader.native_handle()));
            m_reader.join();
        }
    }
    if (m_waiter.joinable() && m_waiter.get_id() != std::this_thread::get_id()) {
        m_waiter.join();
    }

    if (m_hPipeIn != INVALID_HANDLE_VALUE) {
        CloseHandle(m_hPipeIn);
        m_hPipeIn = INVALID_HANDLE_VALUE;
    }
    if (m_hPipeOut != INVALID_HANDLE_VALUE) {
        CloseHandle(m_hPipeOut);
        m_hPipeOut = INVALID_HANDLE_VALUE;
    }
    if (m_hProcess != nullptr) {
        if (WaitForSingleObject(m_hProcess, 1000) == WAIT_TIMEOUT) {
            TerminateProcess(m_hProcess, 1);
            WaitForSingleObject(m_hProcess, 1000);
        }
        CloseHandle(m_hProcess);
        m_hProcess = nullptr;
    }
    if (m_stopEvent != nullptr) {
        CloseHandle(m_stopEvent);
        m_stopEvent = nullptr;
    }

    m_pid = 0;
    return true;
}

IPtyProcess::PtyType ConPtyProcess::type()
{
    return PtyType::ConPty;
}

QString ConPtyProcess::dumpDebugInfo()
{
#ifdef PTYQT_DEBUG
    return QString("PID: %1, Type: %2, Cols: %3, Rows: %4")
            .arg(m_pid).arg(type())
            .arg(m_size.first).arg(m_size.second);
#else
    return QString("Nothing...");
#endif
}

QIODevice *ConPtyProcess::notifier()
{
    return &m_buffer;
}

QByteArray ConPtyProcess::readAll()
{
    return m_buffer.takeAll();
}

qint64 ConPtyProcess::write(const QByteArray &byteArray)
{
    if (m_hPipeOut == INVALID_HANDLE_VALUE || byteArray.isEmpty()) return 0;
    qint64 total = 0;
    while (total < byteArray.size()) {
        DWORD bytesWritten = 0;
        const DWORD length = static_cast<DWORD>(qMin<qint64>(byteArray.size() - total, 65536));
        if (!WriteFile(m_hPipeOut, byteArray.constData() + total, length, &bytesWritten, nullptr) ||
            bytesWritten == 0) {
            m_lastError = QStringLiteral("ConPty Error: Cannot write terminal input (%1)").arg(GetLastError());
            break;
        }
        total += bytesWritten;
    }
    return total;
}

bool ConPtyProcess::isAvailable()
{
#ifdef TOO_OLD_WINSDK
    return false; //very importnant! ConPty can be built, but it doesn't work if built with old sdk and Win10 < 1903
#endif

    const qint32 buildNumber = QSysInfo::kernelVersion().split('.').last().toInt();
    if (buildNumber < CONPTY_MINIMAL_WINDOWS_VERSION)
        return false;
    return m_winContext.init();
}

void ConPtyProcess::moveToThread(QThread *targetThread)
{
    Q_UNUSED(targetThread);
    // The QIODevice notifier stays on the GUI thread; output is delivered by queued calls.
}

int ConPtyProcess::processList() const
{
    return 0;
}
