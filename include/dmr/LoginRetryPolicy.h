// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// When BrandMeister refuses a login, the usual cause is a wrong ID or
// password, and trying again would only repeat the refusal. But a refusal
// that comes AFTER a login that was accepted earlier in the same session is
// not a wrong password: the credentials have not changed. It happened on the
// Pi 500 at 19:27:10 on 2026-12-12, during a network stall, and left every
// later PTT refused until PiDroid was restarted.
//
// refusalRetryDelayMs() gives the pause before the next attempt, or 0 to
// stop and tell the operator (the original behaviour).

#pragma once

#include <cstdint>

namespace PiDroid {

constexpr int      kLoginRefusalRetries  = 4;        // then give up and tell the operator
constexpr uint32_t kLoginRefusalMaxDelay = 120000;   // ms

// loggedInBefore:   a login was accepted earlier in this session
// refusalsInARow:   refusals since the last accepted login, counting this one (1, 2, ...)
// baseMs:           the normal retry pause (10 s)
inline uint32_t refusalRetryDelayMs(bool loggedInBefore, int refusalsInARow, uint32_t baseMs)
{
    if (!loggedInBefore || refusalsInARow < 1 || refusalsInARow > kLoginRefusalRetries)
        return 0;
    uint64_t d = uint64_t(baseMs) << (refusalsInARow - 1);   // 10 s, 20 s, 40 s, 80 s
    return d > kLoginRefusalMaxDelay ? kLoginRefusalMaxDelay : uint32_t(d);
}

} // namespace PiDroid
