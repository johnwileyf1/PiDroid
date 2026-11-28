// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

#include "Logger.h"

#define LOG_INFO(component, msg) \
    PiDroid::Logger::instance().write("INFO", component, msg)

#define LOG_WARN(component, msg) \
    PiDroid::Logger::instance().write("WARN", component, msg)

#define LOG_ERROR(component, msg) \
    PiDroid::Logger::instance().write("ERROR", component, msg)

// LOG_DEBUG evaluates its message only when debug logging is on, so a call
// in a hot path costs one atomic read when it is off.
#define LOG_DEBUG(component, msg) \
    do { \
        if (PiDroid::Logger::instance().debugEnabled()) \
            PiDroid::Logger::instance().write("DEBUG", component, msg); \
    } while (0)
