// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// The DMR login retry rule (include/dmr/LoginRetryPolicy.h): a refusal that
// follows an accepted login is retried with a growing pause; a refusal with
// no earlier success stops at once (wrong ID or password).

#include "dmr/LoginRetryPolicy.h"

#include <cassert>
#include <cstdio>

using namespace PiDroid;

int main()
{
    const uint32_t base = 10000;

    // No earlier success: never retry, whatever the count.
    for (int n = 0; n <= 6; ++n)
        assert(refusalRetryDelayMs(false, n, base) == 0);

    // After a success: 10 s, 20 s, 40 s, 80 s, then stop.
    assert(refusalRetryDelayMs(true, 1, base) == 10000);
    assert(refusalRetryDelayMs(true, 2, base) == 20000);
    assert(refusalRetryDelayMs(true, 3, base) == 40000);
    assert(refusalRetryDelayMs(true, 4, base) == 80000);
    assert(refusalRetryDelayMs(true, 5, base) == 0);
    assert(refusalRetryDelayMs(true, 0, base) == 0);     // not a refusal count
    assert(refusalRetryDelayMs(true, 99, base) == 0);

    // The pause is capped, even with a large base.
    assert(refusalRetryDelayMs(true, 4, 60000) == kLoginRefusalMaxDelay);
    assert(refusalRetryDelayMs(true, 1, 4000000000u) == kLoginRefusalMaxDelay);

    std::printf("login retry policy: all checks passed\n");
    return 0;
}
