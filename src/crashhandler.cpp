#include "crashhandler.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QString>
#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

static char g_crashLogPath[512];
static char g_messagesLogPath[512];
static char g_signalStack[65536];
static volatile sig_atomic_t g_inCrashHandler = 0;

static void writeAll(int fd, const char *data, size_t len)
{
    while (len > 0) {
        ssize_t written = ::write(fd, data, len);
        if (written <= 0)
            return;
        data += written;
        len -= (size_t) written;
    }
}

static void writeLine(int fd, const char *text)
{
    if (!text)
        return;
    writeAll(fd, text, strlen(text));
    writeAll(fd, "\n", 1);
}

static void crashSignalHandler(int sig, siginfo_t *, void *)
{
    if (g_inCrashHandler) {
        _exit(128 + sig);
    }
    g_inCrashHandler = 1;

    int fd = ::open(g_crashLogPath, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0)
        fd = ::open("/tmp/kutegram_crash.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        char sigbuf[128];
        int n = snprintf(sigbuf, sizeof(sigbuf), "\n=== CRASH signal %d ===\n", sig);
        if (n > 0)
            writeAll(fd, sigbuf, (size_t) n);

        void *frames[128];
        int count = backtrace(frames, 128);
        backtrace_symbols_fd(frames, count, fd);

        int maps = ::open("/proc/self/maps", O_RDONLY);
        if (maps >= 0) {
            char buffer[4096];
            ssize_t r;
            while ((r = ::read(maps, buffer, sizeof(buffer))) > 0)
                writeAll(fd, buffer, (size_t) r);
            ::close(maps);
        }
        ::close(fd);
    }
    _exit(128 + sig);
}

static void messageHandler(QtMsgType type, const QMessageLogContext &, const QString &msg)
{
    if (g_inCrashHandler)
        return;

    const char *level = "DEBUG";
    switch (type) {
    case QtDebugMsg: level = "DEBUG"; break;
    case QtWarningMsg: level = "WARN"; break;
    case QtCriticalMsg: level = "CRIT"; break;
    case QtFatalMsg: level = "FATAL"; break;
    case QtInfoMsg: level = "INFO"; break;
    }

    QFile file(QString::fromLatin1(g_messagesLogPath));
    if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        QByteArray line = QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss.zzz ")).toUtf8();
        line += level;
        line += ": ";
        line += msg.toUtf8();
        line += "\n";
        file.write(line);
        file.flush();
    }
}

void installCrashHandler()
{
    const QString dirPath = QDir::homePath() + QStringLiteral("/.config/moe.crx/Kutegram");
    QDir().mkpath(dirPath);
    QByteArray crashPath = (dirPath + QStringLiteral("/crash.log")).toUtf8();
    QByteArray messagesPath = (dirPath + QStringLiteral("/kutegram.log")).toUtf8();
    qstrncpy(g_crashLogPath, crashPath.constData(), sizeof(g_crashLogPath));
    qstrncpy(g_messagesLogPath, messagesPath.constData(), sizeof(g_messagesLogPath));

    qInstallMessageHandler(messageHandler);

    stack_t ss;
    ss.ss_sp = g_signalStack;
    ss.ss_size = sizeof(g_signalStack);
    ss.ss_flags = 0;
    sigaltstack(&ss, 0);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = crashSignalHandler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_SIGINFO | SA_RESETHAND | SA_ONSTACK;
    sigaction(SIGSEGV, &sa, 0);
    sigaction(SIGABRT, &sa, 0);
    sigaction(SIGBUS, &sa, 0);
    sigaction(SIGILL, &sa, 0);
    sigaction(SIGFPE, &sa, 0);
    sigaction(SIGTRAP, &sa, 0);
}
