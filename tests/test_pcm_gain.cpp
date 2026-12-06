// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// tests/test_pcm_gain.cpp
//
// Purpose : Pins the software receive gain in core/PcmGain.h: dB to linear
//           factor, scaling, and holding samples at full scale (counted).
// Usage   : test_pcm_gain        (exit status 0 = pass)
// Deviations: none.

#include "core/PcmGain.h"

#include <cmath>
#include <cstdio>

using PiDroid::applyGain;
using PiDroid::dbToLinear;

static int g_checks = 0;
static int g_failed = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; \
    std::printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static bool near(float a, float b, float eps) { return std::fabs(a - b) <= eps; }

int main()
{
    // dB to linear.
    CHECK(near(dbToLinear(0), 1.0f, 1e-6f));
    CHECK(near(dbToLinear(20), 10.0f, 1e-4f));
    CHECK(near(dbToLinear(6), 1.9953f, 1e-3f));
    CHECK(near(dbToLinear(-6), 0.5012f, 1e-3f));

    // Unity gain changes nothing and limits nothing, even at full scale.
    {
        int16_t p[5] = { 0, 1000, -1000, 32767, -32768 };
        CHECK(applyGain(p, 5, 1.0f) == 0);
        CHECK(p[0] == 0 && p[1] == 1000 && p[2] == -1000);
        CHECK(p[3] == 32767 && p[4] == -32768);
    }

    // +6 dB doubles (rounded), both signs.
    {
        int16_t p[3] = { 1000, -1000, 7 };
        CHECK(applyGain(p, 3, dbToLinear(6)) == 0);
        CHECK(p[0] == 1995);
        CHECK(p[1] == -1995);
        CHECK(p[2] == 14);
    }

    // Attenuation.
    {
        int16_t p[2] = { 1000, -1000 };
        CHECK(applyGain(p, 2, 0.5f) == 0);
        CHECK(p[0] == 500 && p[1] == -500);
    }

    // Samples past full scale are held there and counted; others untouched.
    {
        int16_t p[5] = { 20000, -20000, 100, 16383, -16384 };
        const unsigned lim = applyGain(p, 5, 2.0f);
        CHECK(lim == 2);
        CHECK(p[0] == 32767);
        CHECK(p[1] == -32768);
        CHECK(p[2] == 200);
        CHECK(p[3] == 32766);
        CHECK(p[4] == -32768);       // exactly at the limit: not counted
    }

    // Nothing to do.
    {
        int16_t p[1] = { 5 };
        CHECK(applyGain(p, 0, 4.0f) == 0);
        CHECK(p[0] == 5);
    }

    std::printf("test_pcm_gain: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
