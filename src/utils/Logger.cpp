// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "utils/Logger.h"
#include <QDateTime>
#include <QTextStream>
#include <QMutexLocker>
#include <iostream>

namespace PiDroid {

Logger& Logger::instance()
{
    static Logger inst;
    return inst;
}

Logger::Logger()
    : consoleEcho_(false),
      debugEnabled_(false)
{
}

Logger::~Logger()
{
    if (logFile_.isOpen())
        logFile_.close();
}

void Logger::initialize(const std::string& logFilePath)
{
    QMutexLocker locker(&mutex_);

    if (logFile_.isOpen())
        logFile_.close();

    logFile_.setFileName(QString::fromStdString(logFilePath));

    const QIODevice::OpenMode mode =
        QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text;
    if (!logFile_.open(mode)) {
        std::cerr << "[Logger] WARNING: failed to open log file: "
                  << logFilePath << " - falling back to ./pidroid.log\n";
        logFile_.setFileName(QStringLiteral("pidroid.log"));
        if (!logFile_.open(mode))
            std::cerr << "[Logger] WARNING: fallback log file also failed\n";
    }
}

void Logger::setConsoleEcho(bool enable)
{
    QMutexLocker locker(&mutex_);
    consoleEcho_ = enable;
}

void Logger::setDebugEnabled(bool enable)
{
    QMutexLocker locker(&mutex_);
    debugEnabled_ = enable;
}

void Logger::write(const std::string& level,
                   const std::string& component,
                   const std::string& message)
{
    QMutexLocker locker(&mutex_);

    QString ts = QDateTime::currentDateTime()
                     .toString("yyyy-MM-dd hh:mm:ss.zzz");

    QString line = QString("%1 [%2] [%3] %4\n")
                       .arg(ts)
                       .arg(QString::fromStdString(level))
                       .arg(QString::fromStdString(component))
                       .arg(QString::fromStdString(message));

    if (logFile_.isOpen()) {
        QTextStream out(&logFile_);
        out << line;
        out.flush();
    }

    if (consoleEcho_) {
        std::cout << line.toStdString();
        std::cout.flush();
    }
}

} // namespace PiDroid
