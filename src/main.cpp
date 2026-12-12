// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "app/Version.h"
#include "app/PiPaths.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QStandardPaths>
#include "gui/MainWindow.h"
#include "gui/ScreenFit.h"
#include "utils/Logger.h"
#include <QMutex>
#include <QMutexLocker>
#include <QSet>
#include <QString>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
QtMessageHandler g_prevHandler = nullptr;

// Platform-plugin chatter (e.g. Wayland refusing QWindow::requestActivate())
// is harmless. Record each distinct message once in pidroid.log and keep it
// off the console. Everything else goes through Qt's normal output.
void piMessageFilter(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    const char *cat = ctx.category ? ctx.category : "";
    if (std::strncmp(cat, "qt.qpa.wayland", 14) == 0
        && type != QtCriticalMsg && type != QtFatalMsg) {
        static QMutex mutex;
        static QSet<QString> seen;
        QMutexLocker lock(&mutex);
        if (!seen.contains(msg)) {
            seen.insert(msg);
            PiDroid::Logger::instance().write("INFO", "QtWayland", msg.toStdString());
        }
        return;
    }
    if (g_prevHandler) {
        g_prevHandler(type, ctx, msg);
    } else {
        std::fprintf(stderr, "%s\n", qPrintable(qFormatLogMessage(type, ctx, msg)));
        std::fflush(stderr);
        if (type == QtFatalMsg) std::abort();
    }
}
// Log lives in PiPaths::logDir() (~/.local/share/pidroid on a normal run,
// <PIDROID_HOME>/logs in a dev run), not the current directory. The
// previous run's log is kept as pidroid.log.1. If the directory cannot be
// made, use ./pidroid.log; Logger also falls back to that name if the
// chosen file cannot be opened.
QString piPrepareLogPath()
{
    const QString dir = PiDroid::PiPaths::logDir();
    if (dir.isEmpty() || !QDir().mkpath(dir))
        return QStringLiteral("pidroid.log");
    const QString path = dir + QStringLiteral("/pidroid.log");
    if (QFileInfo(path).size() > 0) {
        const QString prev = path + QStringLiteral(".1");
        QFile::remove(prev);
        QFile::rename(path, prev);
    }
    return path;
}
} // namespace

int main(int argc, char *argv[])
{
    // High-DPI: must be set before the QApplication object exists.
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif
    // Short PulseAudio/PipeWire stream buffers (default ~2 s). 40 ms keeps the
    // mic callbacks (and the TX level meter) near 40 ms.
    if (!qEnvironmentVariableIsSet("PULSE_LATENCY_MSEC"))
        qputenv("PULSE_LATENCY_MSEC", "40");
    QApplication app(argc, argv);

    // Minimal logging: INFO/WARN/ERROR to file only.
    // Debug and console echo disabled for performance —
    // heavy logging on timing-critical threads causes audio stuttering.
    const QString logPath = piPrepareLogPath();
    PiDroid::Logger::instance().initialize(logPath.toStdString());
    PiDroid::Logger::instance().setConsoleEcho(false);
    PiDroid::Logger::instance().setDebugEnabled(false);
    g_prevHandler = qInstallMessageHandler(piMessageFilter);
    PiDroid::Logger::instance().write("INFO", "Main", "PiDroid v" PIDROID_VERSION " starting");
    PiDroid::Logger::instance().write("INFO", "Main",
        "log file: " + logPath.toStdString());

    PiDroid::MainWindow window;
    // Open at the layout's preferred size, but never larger than the screen.
    window.resize(PiDroid::fittedSize(&window, window.sizeHint()));
    window.show();

    return app.exec();
}
