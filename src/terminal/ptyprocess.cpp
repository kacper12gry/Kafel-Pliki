#include "ptyprocess.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <pty.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <vector>

static winsize sizeOf(int cols, int rows) { winsize w {}; w.ws_col = ushort(cols); w.ws_row = ushort(rows); return w; }

QString Pty::start(const QStringList &command, const QString &dir, int cols, int rows)
{
    // wszystko gotowe przed fork(): w potomku wolno już tylko wołać jądro
    const QString program = QStandardPaths::findExecutable(command.value(0));
    if (program.isEmpty()) return QString::fromLocal8Bit(strerror(ENOENT));
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("TERM"), QStringLiteral("xterm-256color"));
    env.insert(QStringLiteral("COLORTERM"), QStringLiteral("truecolor"));
    env.insert(QStringLiteral("TERM_PROGRAM"), QStringLiteral("kafel-terminal"));
    env.insert(QStringLiteral("TERM_PROGRAM_VERSION"), QCoreApplication::applicationVersion());
    for (const char *n : { "COLUMNS", "LINES", "VTE_VERSION", "KONSOLE_VERSION", "WINDOWID" }) env.remove(QLatin1String(n));       // ślady terminala, z którego nas uruchomiono
    std::vector<QByteArray> strings;
    for (const QString &a : command) strings.push_back(a.toLocal8Bit());
    const size_t args = strings.size();
    for (const QString &e : env.toStringList()) strings.push_back(e.toLocal8Bit());
    std::vector<char *> argv, envp;
    for (size_t i = 0; i < strings.size(); ++i) (i < args ? argv : envp).push_back(strings[i].data());
    argv.push_back(nullptr); envp.push_back(nullptr);
    const QByteArray path = QFile::encodeName(program), where = QFile::encodeName(QFileInfo(dir).isDir() ? dir : QDir::homePath());

    winsize size = sizeOf(cols, rows);
    termios mode {};
    mode.c_iflag = ICRNL | IXON | IUTF8 | BRKINT;
    mode.c_oflag = OPOST | ONLCR;
    mode.c_cflag = CS8 | CREAD | HUPCL;
    mode.c_lflag = ISIG | ICANON | IEXTEN | ECHO | ECHOE | ECHOK | ECHOCTL | ECHOKE;
    cfsetspeed(&mode, B38400);
    const char keys[][2] = { { VINTR, 3 }, { VQUIT, 28 }, { VERASE, 127 }, { VKILL, 21 }, { VEOF, 4 }, { VSTART, 17 }, { VSTOP, 19 }, { VSUSP, 26 },
                             { VREPRINT, 18 }, { VWERASE, 23 }, { VLNEXT, 22 }, { VDISCARD, 15 }, { VMIN, 1 }, { VTIME, 0 } };
    for (const auto &k : keys) mode.c_cc[int(k[0])] = cc_t(k[1]);

    int fd = -1;
    const pid_t pid = forkpty(&fd, nullptr, &mode, &size);
    if (pid < 0) return QString::fromLocal8Bit(strerror(errno));
    if (pid == 0) {
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, nullptr);
        for (int s = 1; s < 32; ++s) signal(s, SIG_DFL);
        syscall(SYS_close_range, 3u, ~0u, 0u);
        if (chdir(where.constData()) != 0 && chdir("/") != 0) _exit(126);
        execve(path.constData(), argv.data(), envp.data());
        _exit(127);
    }
    m_fd = fd;
    m_pid = pid;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    m_in = std::make_unique<QSocketNotifier>(fd, QSocketNotifier::Read);
    connect(m_in.get(), &QSocketNotifier::activated, this, [this] { if (!read(128 * 1024)) m_in->setEnabled(false); });
    m_ready = std::make_unique<QSocketNotifier>(fd, QSocketNotifier::Write);
    m_ready->setEnabled(false);
    connect(m_ready.get(), &QSocketNotifier::activated, this, &Pty::flush);
    // koniec samej powłoki, a nie zamknięcie terminala: program zostawiony w tle trzyma go otwartego
    m_pidfd = int(syscall(SYS_pidfd_open, pid, 0));
    if (m_pidfd >= 0) {
        m_end = std::make_unique<QSocketNotifier>(m_pidfd, QSocketNotifier::Read);
        connect(m_end.get(), &QSocketNotifier::activated, this, &Pty::ended);
    }
    return {};
}

bool Pty::read(int limit)
{
    char buf[32768];
    while (limit > 0) {
        const ssize_t n = ::read(m_fd, buf, sizeof buf);
        if (n > 0) { limit -= int(n); emit received(QByteArray(buf, n)); if (m_fd < 0) return true; continue; }
        if (n < 0 && errno == EINTR) continue;
        return n < 0 && errno == EAGAIN;                        // EIO: nikt już nie trzyma terminala
    }
    return true;
}

void Pty::write(const QByteArray &data)
{
    if (m_fd < 0 || data.isEmpty()) return;
    m_out += data;
    flush();
}

void Pty::flush()
{
    while (!m_out.isEmpty()) {
        const ssize_t n = ::write(m_fd, m_out.constData(), m_out.size());
        if (n > 0) { m_out.remove(0, n); continue; }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno != EAGAIN) m_out.clear();
        break;
    }
    if (m_ready) m_ready->setEnabled(!m_out.isEmpty());
}

void Pty::resize(int cols, int rows)
{
    const winsize w = sizeOf(cols, rows);
    if (m_fd >= 0) ioctl(m_fd, TIOCSWINSZ, &w);
}

void Pty::ended()
{
    int status = 0;
    if (waitpid(m_pid, &status, WNOHANG) != m_pid) return;
    m_pid = 0;
    m_end->setEnabled(false);
    read(1024 * 1024);                                          // ostatnie słowa programu
    closeAll();
    emit finished(WIFSIGNALED(status) ? 128 + WTERMSIG(status) : WEXITSTATUS(status));
}

void Pty::closeAll()
{
    // Notifiery znikają później: closeAll() bywa wołane z ich własnego sygnału
    for (auto *n : { &m_in, &m_ready, &m_end }) if (*n) { (*n)->setEnabled(false); n->release()->deleteLater(); }
    if (m_fd >= 0) ::close(m_fd);
    if (m_pidfd >= 0) ::close(m_pidfd);
    m_fd = m_pidfd = -1;
}

Pty::~Pty()
{
    const pid_t pid = m_pid;
    closeAll();                                                 // jądro wysyła SIGHUP programowi na pierwszym planie
    if (pid <= 0) return;
    ::kill(pid, SIGHUP);
    waitpid(pid, nullptr, WNOHANG);                             // jeszcze działa: po nas posprząta init
}

QString Pty::foreground() const
{
    if (m_fd < 0 || m_pid <= 0) return {};
    const pid_t group = tcgetpgrp(m_fd);
    if (group <= 0 || group == m_pid) return {};
    QFile f(QStringLiteral("/proc/%1/comm").arg(group));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

QString Pty::directory() const
{
    return m_pid > 0 ? QFile::symLinkTarget(QStringLiteral("/proc/%1/cwd").arg(m_pid)) : QString();
}
