#include <QApplication>
#include <QStyleFactory>
#include <QDir>
#include <QDebug>
#include <QStandardPaths>
#include <QDateTime>
#include <QFile>
#include <QTextStream>

#include "mainwindow.h"
#include "global.h"

#include <gst/gst.h>

#include <windows.h>
#include <csignal>
#include <cstdlib>
#include <exception>

static QFile *logFile = nullptr;
static char g_crashLogPath[MAX_PATH] = {0};

static void writeToLog(const char *msg)
{
    HANDLE hFile = CreateFileA(g_crashLogPath, FILE_APPEND_DATA,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(hFile, msg, strlen(msg), &written, NULL);
        CloseHandle(hFile);
    }
}

LONG WINAPI crashHandler(EXCEPTION_POINTERS *exInfo)
{
    char buf[512];
    wsprintfA(buf,
        "\r\n[CRASH] Exception code: 0x%08lX at address: 0x%p\r\n",
        exInfo->ExceptionRecord->ExceptionCode,
        exInfo->ExceptionRecord->ExceptionAddress);
    writeToLog(buf);
    return EXCEPTION_EXECUTE_HANDLER;
}

static void abortHandler(int sig)
{
    char buf[256];
    wsprintfA(buf, "\r\n[CRASH] SIGABRT (signal %d) received - abort() called\r\n", sig);
    writeToLog(buf);
    _exit(1);
}

static void terminateHandler()
{
    writeToLog("\r\n[CRASH] std::terminate() called - unhandled C++ exception\r\n");
    _exit(1);
}

void logMessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    Q_UNUSED(context)
    if (!logFile) return;

    QString level;
    switch (type) {
    case QtDebugMsg:    level = "DEBUG"; break;
    case QtInfoMsg:     level = "INFO"; break;
    case QtWarningMsg:  level = "WARN"; break;
    case QtCriticalMsg: level = "CRIT"; break;
    case QtFatalMsg:    level = "FATAL"; break;
    }

    QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz");
    QTextStream out(logFile);
    out << timestamp << " [" << level << "] " << msg << "\n";
    out.flush();
}

int main(int argc, char *argv[])
{
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    QApplication app(argc, argv);
    app.setApplicationName(global::name);
    app.setApplicationVersion(global::version);

    // Setup file logging to Documents/Recorder/recorder.log
    QString logDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/Recorder";
    QDir().mkpath(logDir);
    logFile = new QFile(logDir + "/recorder.log");
    logFile->open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
    qInstallMessageHandler(logMessageHandler);

    // Setup Windows crash handler
    QString crashLogPath = logDir + "/recorder.log";
    QByteArray crashLogBytes = crashLogPath.toLocal8Bit();
    strncpy(g_crashLogPath, crashLogBytes.constData(), MAX_PATH - 1);
    SetUnhandledExceptionFilter(crashHandler);
    signal(SIGABRT, abortHandler);
    signal(SIGSEGV, abortHandler);
    signal(SIGFPE, abortHandler);
    signal(SIGILL, abortHandler);
    std::set_terminate(terminateHandler);

    // GStreamer path setup (Windows)
    // Try local gstreamer/ next to exe first, then system installation
    QString appDir = QCoreApplication::applicationDirPath();
    QString gstRoot = appDir + "/gstreamer";
    if (!QDir(gstRoot).exists()) {
        gstRoot = "C:/Program Files/gstreamer/1.0/mingw_x86_64";
    }
    if (!QDir(gstRoot).exists()) {
        gstRoot = QDir::currentPath() + "/gstreamer";
    }

    QString pathEnv = gstRoot + "/bin;" + appDir + ";" + qgetenv("PATH");
    qputenv("PATH", pathEnv.toUtf8());

    QString pluginPath = gstRoot + "/lib/gstreamer-1.0";
    if (QDir(pluginPath).exists()) {
        qputenv("GST_PLUGIN_PATH_1_0", pluginPath.toUtf8());
        qputenv("GST_PLUGIN_SYSTEM_PATH_1_0", "");  // don't scan system plugins
    }

    // Disable plugin scanner (load in-process) for portability
    qputenv("GST_PLUGIN_SCANNER", "");

    // Init GStreamer
    gst_init(&argc, &argv);

    qDebug() << "[Recorder] Starting" << global::name << "v" << global::version;

    QvkMainWindow *w = new QvkMainWindow;
    // Window visibility is controlled by loadSavedCredentials():
    // - If auto-login (credentials exist): stays hidden, works from tray
    // - If login needed: shows login page
    if (!w->canAutoLogin()) {
        w->show();
    }

    return app.exec();
}
