// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// tests/test_playback_buffer.cpp
//
// Purpose : Pins the playback cushion sizes in core/PlaybackBuffer.h: the YSF
//           values are fixed and the DMR values follow the
//           pre-roll in fixed proportion, within limits.
// Usage   : test_playback_buffer        (exit status 0 = pass)
// Deviations: none.

#include "core/PlaybackBuffer.h"

#include <cstdio>

using PiDroid::PlaybackBuffer;
using PiDroid::dmrPlayback;
using PiDroid::ysfPlayback;

static int g_checks = 0;
static int g_failed = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; \
    std::printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

int main()
{
    // YSF: the fixed values, typed here on purpose.
    {
        const PlaybackBuffer y = ysfPlayback();
        CHECK(y.jitterMs == 80);
        CHECK(y.prerollMs == 200);
        CHECK(y.refillMs == 120);
    }

    // DMR default (350 ms): the values measured on the Pi.
    {
        const PlaybackBuffer d = dmrPlayback(350);
        CHECK(d.jitterMs == 100);
        CHECK(d.prerollMs == 350);
        CHECK(d.refillMs == 250);
    }

    // Limits.
    {
        const PlaybackBuffer lo = dmrPlayback(10);
        CHECK(lo.prerollMs == 150);
        CHECK(lo.jitterMs == 42);
        CHECK(lo.refillMs == 107);
        const PlaybackBuffer hi = dmrPlayback(5000);
        CHECK(hi.prerollMs == 600);
        CHECK(hi.jitterMs == 171);
        CHECK(hi.refillMs == 428);
    }

    // Just either side of the limits.
    CHECK(dmrPlayback(149).prerollMs == 150);
    CHECK(dmrPlayback(150).prerollMs == 150);
    CHECK(dmrPlayback(151).prerollMs == 151);
    CHECK(dmrPlayback(599).prerollMs == 599);
    CHECK(dmrPlayback(600).prerollMs == 600);
    CHECK(dmrPlayback(601).prerollMs == 600);

    // The order the playback code needs: jitter <= refill <= preroll, and
    // jitter at least the 40 ms the environment override allows.
    for (int p = 150; p <= 600; p += 10) {
        const PlaybackBuffer d = dmrPlayback(p);
        CHECK(d.jitterMs >= 40);
        CHECK(d.jitterMs <= d.refillMs);
        CHECK(d.refillMs <= d.prerollMs);
    }

    std::printf("test_playback_buffer: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
