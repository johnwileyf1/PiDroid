// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

#include <atomic>
#include <string>
#include <QFile>
#include <QMutex>

namespace PiDroid {

class Logger
{
public:
    static Logger& instance();

    void initialize(const std::string& logFilePath);

    // Core logging API
    void write(const std::string& level,
               const std::string& component,
               const std::string& message);

    // Control whether INFO/WARN/ERROR also echo to stdout.
    // Call Logger::instance().setConsoleEcho(true) early in main()
    // to see all log output on the terminal without needing to tail
    // the log file during a diagnostic session.
    void setConsoleEcho(bool enable);

    // Control whether DEBUG messages are written at all.
    // Off by default to keep logs clean in normal operation.
    void setDebugEnabled(bool enable);
    bool debugEnabled() const
    {
        return debugEnabled_.load(std::memory_order_relaxed);
    }

private:
    Logger();
    ~Logger();

    QFile  logFile_;
    QMutex mutex_;

    bool consoleEcho_   = false;
    std::atomic<bool> debugEnabled_{false};
};

} // namespace PiDroid
