#include "unixptyprocess.h"
#include <utility>

#include <termios.h>
#include <errno.h>
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_BSD4)
#include <utmpx.h>
#endif
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <stdlib.h>
#include <QFileInfo>
#include <QCoreApplication>
#include <signal.h>

/* for pty_getproc */
#if defined(__linux__)
#include <stdio.h>
#include <stdint.h>

// support for build with MUSL on Alpine Linux
#ifndef _PATH_UTMPX
#include <sys/time.h>
# define _PATH_UTMPX	"/var/log/utmp"
#endif

#elif defined(__APPLE__)
#include <sys/sysctl.h>
#include <libproc.h>
#endif

static char *pty_getproc(int fd, char *tty);


UnixPtyProcess::UnixPtyProcess()
{
    connect(&m_shellProcess, &QProcess::finished, this, &UnixPtyProcess::finished);
}

UnixPtyProcess::~UnixPtyProcess()
{
    kill();
}

bool UnixPtyProcess::startProcess(const QString &shellPath, const QStringList &arguments, const QString &workingDirectory, QStringList environment, qint16 cols, qint16 rows)
{
    if (m_shellProcess.state() != QProcess::NotRunning) {
        m_lastError = QStringLiteral("Terminal process is already running");
        return false;
    }

    m_shellReadBuffer.clear();
    m_lastError.clear();
    const QFileInfo fi(shellPath);
    if (fi.isRelative() || !fi.isFile() || !fi.isExecutable()) {
        m_lastError = QStringLiteral("Invalid shell executable: %1").arg(shellPath);
        return false;
    }
#ifdef Q_OS_MAC
    m_shellName = fi.fileName();
#else
    m_shellName = shellPath;
#endif

    m_shellPath = shellPath;
    m_size = QPair<qint16, qint16>(cols, rows);

    int rc = 0;

    m_shellProcess.m_handleMaster = ::posix_openpt(O_RDWR | O_NOCTTY);
    if (m_shellProcess.m_handleMaster < 0)
    {
        m_lastError = QString("UnixPty Error: unable to open master -> %1").arg(strerror(errno));
        closePty();
        return false;
    }

    m_shellProcess.m_handleSlaveName = ptsname(m_shellProcess.m_handleMaster);
    if ( m_shellProcess.m_handleSlaveName.isEmpty())
    {
        m_lastError = QString("UnixPty Error: unable to get slave name -> %1").arg(strerror(errno));
        closePty();
        return false;
    }

    rc = grantpt(m_shellProcess.m_handleMaster);
    if (rc != 0)
    {
        m_lastError = QString("UnixPty Error: unable to change perms for slave -> %1").arg(strerror(errno));
        closePty();
        return false;
    }

    rc = unlockpt(m_shellProcess.m_handleMaster);
    if (rc != 0)
    {
        m_lastError = QString("UnixPty Error: unable to unlock slave -> %1").arg(strerror(errno));
        closePty();
        return false;
    }

    m_shellProcess.m_handleSlave = ::open(m_shellProcess.m_handleSlaveName.toLatin1().data(), O_RDWR | O_NOCTTY);
    if (m_shellProcess.m_handleSlave < 0)
    {
        m_lastError = QString("UnixPty Error: unable to open slave -> %1").arg(strerror(errno));
        closePty();
        return false;
    }

    rc = fcntl(m_shellProcess.m_handleMaster, F_SETFD, FD_CLOEXEC);
    if (rc == -1)
    {
        m_lastError = QString("UnixPty Error: unable to set flags for master -> %1").arg(strerror(errno));
        closePty();
        return false;
    }

    rc = fcntl(m_shellProcess.m_handleSlave, F_SETFD, FD_CLOEXEC);
    if (rc == -1)
    {
        m_lastError = QString("UnixPty Error: unable to set flags for slave -> %1").arg(strerror(errno));
        closePty();
        return false;
    }

    // Keep the shell's slave blocking. Only the GUI side uses readiness notifications.
    const int flags = fcntl(m_shellProcess.m_handleMaster, F_GETFL);
    if (flags < 0 || fcntl(m_shellProcess.m_handleMaster, F_SETFL, flags | O_NONBLOCK) < 0) {
        m_lastError = QStringLiteral("Unable to configure terminal I/O: %1").arg(strerror(errno));
        closePty();
        return false;
    }

    struct ::termios ttmode;
    rc = tcgetattr(m_shellProcess.m_handleMaster, &ttmode);
    if (rc != 0)
    {
        m_lastError = QString("UnixPty Error: termios fail -> %1").arg(strerror(errno));
        closePty();
        return false;
    }

    ttmode.c_iflag = ICRNL | IXON | IXANY | IMAXBEL | BRKINT;
#if defined(IUTF8)
    ttmode.c_iflag |= IUTF8;
#endif

    ttmode.c_oflag = OPOST | ONLCR;
    ttmode.c_cflag = CREAD | CS8 | HUPCL;
    ttmode.c_lflag = ICANON | ISIG | IEXTEN | ECHO | ECHOE | ECHOK | ECHOKE | ECHOCTL;

    ttmode.c_cc[VEOF] = 4;
    ttmode.c_cc[VEOL] = -1;
    ttmode.c_cc[VEOL2] = -1;
    ttmode.c_cc[VERASE] = 0x7f;
    ttmode.c_cc[VWERASE] = 23;
    ttmode.c_cc[VKILL] = 21;
    ttmode.c_cc[VREPRINT] = 18;
    ttmode.c_cc[VINTR] = 3;
    ttmode.c_cc[VQUIT] = 0x1c;
    ttmode.c_cc[VSUSP] = 26;
    ttmode.c_cc[VSTART] = 17;
    ttmode.c_cc[VSTOP] = 19;
    ttmode.c_cc[VLNEXT] = 22;
    ttmode.c_cc[VDISCARD] = 15;
    ttmode.c_cc[VMIN] = 1;
    ttmode.c_cc[VTIME] = 0;

#if (__APPLE__)
    ttmode.c_cc[VDSUSP] = 25;
    ttmode.c_cc[VSTATUS] = 20;
#endif

    cfsetispeed(&ttmode, B38400);
    cfsetospeed(&ttmode, B38400);

    rc = tcsetattr(m_shellProcess.m_handleMaster, TCSANOW, &ttmode);
    if (rc != 0)
    {
        m_lastError = QString("UnixPty Error: unable to set associated params -> %1").arg(strerror(errno));
        closePty();
        return false;
    }

    if (!resize(cols, rows)) {
        m_lastError = QStringLiteral("Unable to set terminal size: %1").arg(strerror(errno));
        closePty();
        return false;
    }

    QProcessEnvironment envFormat;
    envFormat.insert("TERM", "xterm-256color");
    envFormat.insert("ITERM_PROFILE", "Default");
    envFormat.insert("XPC_FLAGS", "0x0");
    envFormat.insert("XPC_SERVICE_NAME", "0");
    envFormat.insert("INIT_CWD", QCoreApplication::applicationDirPath());
    envFormat.insert("COMMAND_MODE", "unix2003");
    envFormat.insert("COLORTERM", "truecolor");

    for (const QString &entry : environment) {
        const qsizetype separator = entry.indexOf(QLatin1Char('='));
        if (separator > 0) {
            envFormat.insert(entry.left(separator), entry.mid(separator + 1));
        }
    }
    m_shellProcess.setWorkingDirectory(workingDirectory);
    m_shellProcess.setProcessEnvironment(envFormat);
    m_shellProcess.setReadChannel(QProcess::StandardOutput);
    m_shellProcess.setChildProcessModifier([this]() {
        m_shellProcess.setupPtyChildProcess();
    });
    m_shellProcess.start(m_shellPath, arguments);
    if (!m_shellProcess.waitForStarted()) {
        m_lastError = m_shellProcess.errorString();
        kill();
        return false;
    }

    m_pid = m_shellProcess.processId();
    const int master = m_shellProcess.m_handleMaster;
    m_readMasterNotify = new QSocketNotifier(master, QSocketNotifier::Read, &m_shellProcess);
    m_writeMasterNotify = new QSocketNotifier(master, QSocketNotifier::Write, &m_shellProcess);
    m_writeMasterNotify->setEnabled(false);
    connect(m_readMasterNotify, &QSocketNotifier::activated, this, &UnixPtyProcess::readOutput);
    connect(m_writeMasterNotify, &QSocketNotifier::activated, this, &UnixPtyProcess::flushInput);
    emit started();
    return true;
}

bool UnixPtyProcess::resize(qint16 cols, qint16 rows)
{
    struct winsize winp;
    winp.ws_col = cols;
    winp.ws_row = rows;
    winp.ws_xpixel = 0;
    winp.ws_ypixel = 0;

    bool res =  ((ioctl(m_shellProcess.m_handleMaster, TIOCSWINSZ, &winp) != -1) && (ioctl(m_shellProcess.m_handleSlave, TIOCSWINSZ, &winp) != -1) );

    if (res)
    {
        m_size = QPair<qint16, qint16>(cols, rows);
    }

    return res;
}

void UnixPtyProcess::closePty()
{
    for (auto *notifier : {m_readMasterNotify, m_writeMasterNotify}) {
        if (!notifier) continue;
        notifier->setEnabled(false);
        notifier->deleteLater();
    }
    m_readMasterNotify = m_writeMasterNotify = nullptr;
    m_pendingInput.clear();
    m_pid = 0;
    m_shellProcess.m_handleSlaveName.clear();
    for (auto *fd : {&m_shellProcess.m_handleSlave, &m_shellProcess.m_handleMaster}) {
        if (*fd >= 0) ::close(std::exchange(*fd, -1));
    }
}

bool UnixPtyProcess::kill()
{
    closePty();
    if (m_shellProcess.state() != QProcess::NotRunning) {
        m_shellProcess.terminate();
        if (!m_shellProcess.waitForFinished(1000) && m_shellProcess.state() != QProcess::NotRunning) {
            m_shellProcess.kill();
            m_shellProcess.waitForFinished(1000);
        }
    }
    return m_shellProcess.state() == QProcess::NotRunning;
}

IPtyProcess::PtyType UnixPtyProcess::type()
{
    return IPtyProcess::UnixPty;
}

QString UnixPtyProcess::dumpDebugInfo()
{
#ifdef PTYQT_DEBUG
    return QString("PID: %1, In: %2, Out: %3, Type: %4, Cols: %5, Rows: %6, IsRunning: %7, Shell: %8, SlaveName: %9")
            .arg(m_pid).arg(m_shellProcess.m_handleMaster).arg(m_shellProcess.m_handleSlave).arg(type())
            .arg(m_size.first).arg(m_size.second).arg(m_shellProcess.state() == QProcess::Running)
            .arg(m_shellPath).arg(m_shellProcess.m_handleSlaveName);
#else
    return QString("Nothing...");
#endif
}

QIODevice *UnixPtyProcess::notifier()
{
    return &m_shellProcess;
}

QByteArray UnixPtyProcess::readAll()
{
    QByteArray tmpBuffer =  m_shellReadBuffer;
    m_shellReadBuffer.clear();
    return tmpBuffer;
}

qint64 UnixPtyProcess::write(const QByteArray &byteArray)
{
    if (!m_writeMasterNotify) return -1;
    m_pendingInput.append(byteArray);
    // A slow reader can fill the PTY. Preserve order across subsequent key presses.
    return flushInput() ? byteArray.size() : -1;
}

bool UnixPtyProcess::flushInput()
{
    if (!m_writeMasterNotify) return false;
    while (!m_pendingInput.isEmpty()) {
        const auto count = ::write(m_shellProcess.m_handleMaster, m_pendingInput.constData(), m_pendingInput.size());
        if (count > 0) {
            m_pendingInput.remove(0, count);
            continue;
        }
        if (count < 0 && errno == EINTR) continue;
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            m_writeMasterNotify->setEnabled(true);
            return true;
        }
        m_lastError = QStringLiteral("Cannot write terminal input: %1").arg(strerror(count < 0 ? errno : EIO));
        m_pendingInput.clear();
        m_writeMasterNotify->setEnabled(false);
        return false;
    }
    m_writeMasterNotify->setEnabled(false);
    return true;
}

bool UnixPtyProcess::isAvailable()
{
    //todo check something more if required
    return true;
}

int UnixPtyProcess::processList() const
{
    QString proc = getUnixProc();
    if (proc.isEmpty()) {
        return 0;
    }
    if (proc == m_shellName) {
        return 1;
    }
    return 2;
}

QString UnixPtyProcess::getUnixProc() const
{
    QString tmp;
    char *buf = pty_getproc(m_shellProcess.m_handleMaster,m_shellProcess.m_handleSlaveName.toUtf8().data());
    if (buf) {
        tmp = QString::fromUtf8(buf);
        free(buf);
    }
    return tmp;
}

void UnixPtyProcess::finished()
{
    // QProcess may report exit before the last PTY read notification.
    readOutput();
    closePty();
    emit exited();
}

void UnixPtyProcess::readOutput()
{
    if (!m_readMasterNotify) return;
    char buffer[4096];
    qsizetype received = 0;
    // Yield to the event loop under continuous output.
    while (received < 65536) {
        const auto count = ::read(m_shellProcess.m_handleMaster, buffer, sizeof(buffer));
        if (count > 0) {
            m_shellReadBuffer.append(buffer, count);
            received += count;
            continue;
        }
        if (count < 0 && errno == EINTR) continue;
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        if (count < 0 && errno != EIO)
            m_lastError = QStringLiteral("Cannot read terminal output: %1").arg(strerror(errno));
        m_readMasterNotify->setEnabled(false);
        break;
    }
    if (received) m_shellProcess.emitReadyRead();
}

void UnixPtyProcess::moveToThread(QThread *targetThread)
{
    m_shellProcess.moveToThread(targetThread);
}


void ShellProcess::setupPtyChildProcess()
{
    signal(SIGINT, SIG_DFL);
    for (int fd : {STDIN_FILENO, STDOUT_FILENO, STDERR_FILENO}) {
        if (dup2(m_handleSlave, fd) < 0) failChildProcessModifier("dup2", errno);
    }
    const pid_t sid = setsid();
    if (sid < 0) failChildProcessModifier("setsid", errno);
    if (ioctl(m_handleSlave, TIOCSCTTY, 0) < 0) failChildProcessModifier("TIOCSCTTY", errno);
    if (tcsetpgrp(m_handleSlave, sid) < 0) failChildProcessModifier("tcsetpgrp", errno);

#if !defined(Q_OS_ANDROID) && !defined(Q_OS_BSD4)
    // on Android imposible to put record to the 'utmp' file
    struct utmpx utmpxInfo;
    memset(&utmpxInfo, 0, sizeof(utmpxInfo));

    strncpy(utmpxInfo.ut_user, qgetenv("USER"), sizeof(utmpxInfo.ut_user));

    QString device(m_handleSlaveName);
    if (device.startsWith("/dev/"))
        device = device.mid(5);

    const QByteArray deviceName = device.toLatin1();
    const QByteArray id = deviceName.right(sizeof(utmpxInfo.ut_id));
    strncpy(utmpxInfo.ut_line, deviceName.constData(), sizeof(utmpxInfo.ut_line));
    strncpy(utmpxInfo.ut_id, id.constData(), sizeof(utmpxInfo.ut_id));

    struct timeval tv;
    gettimeofday(&tv, 0);
    utmpxInfo.ut_tv.tv_sec = tv.tv_sec;
    utmpxInfo.ut_tv.tv_usec = tv.tv_usec;

    utmpxInfo.ut_type = USER_PROCESS;
    utmpxInfo.ut_pid = getpid();

    utmpxname(_PATH_UTMPX);
    setutxent();
    pututxline(&utmpxInfo);
    endutxent();

#if !defined(Q_OS_UNIX)
    updwtmpx(_PATH_UTMPX, &loginInfo);
#endif

#endif
}

/**
 * pty_getproc
 * Taken from tmux.
 */

// Taken from: tmux (http://tmux.sourceforge.net/)
// Copyright (c) 2009 Nicholas Marriott <nicm@users.sourceforge.net>
// Copyright (c) 2009 Joshua Elsasser <josh@elsasser.org>
// Copyright (c) 2009 Todd Carson <toc@daybefore.net>
//
// Permission to use, copy, modify, and distribute this software for any
// purpose with or without fee is hereby granted, provided that the above
// copyright notice and this permission notice appear in all copies.
//
// THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
// WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
// MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
// ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
// WHATSOEVER RESULTING FROM LOSS OF MIND, USE, DATA OR PROFITS, WHETHER
// IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING
// OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

#if defined(__linux__)

static char *
pty_getproc(int fd, char *tty) {
  FILE *f;
  char *path, *buf;
  size_t len;
  int ch;
  pid_t pgrp;
  int r;

  if ((pgrp = tcgetpgrp(fd)) == -1) {
    return NULL;
  }

  r = asprintf(&path, "/proc/%lld/cmdline", (long long)pgrp);
  if (r == -1 || path == NULL) return NULL;

  if ((f = fopen(path, "r")) == NULL) {
    free(path);
    return NULL;
  }

  free(path);

  len = 0;
  buf = NULL;
  while ((ch = fgetc(f)) != EOF) {
    if (ch == '\0') break;
    buf = (char *)realloc(buf, len + 2);
    if (buf == NULL) return NULL;
    buf[len++] = ch;
  }

  if (buf != NULL) {
    buf[len] = '\0';
  }

  fclose(f);
  return buf;
}

#elif defined(__APPLE__)

static char *
pty_getproc(int fd, char *tty) {
  int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, 0 };
  size_t size;
  struct kinfo_proc kp;

  if ((mib[3] = tcgetpgrp(fd)) == -1) {
    return NULL;
  }

  size = sizeof kp;
  if (sysctl(mib, 4, &kp, &size, NULL, 0) == -1 || size != sizeof kp) {
    return NULL;
  }

  if (*kp.kp_proc.p_comm == '\0') {
    return NULL;
  }

  return strdup(kp.kp_proc.p_comm);
}

#else

static char *
pty_getproc(int fd, char *tty) {
  return NULL;
}

#endif
