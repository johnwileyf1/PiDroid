// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// tests/test_rx_leveler.cpp
// Pins core/RxLeveler.h: quiet talkers are raised, loud ones lowered, noise and
// pauses never raise the gain, the gain stays in range, no click at gap edges.

#include "core/RxLeveler.h"

#include <cmath>
#include <cstdio>
#include <vector>

using PiDroid::RxLeveler;

static int g_checks = 0, g_failed = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_failed; \
    std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// 160-sample chunk of a 500 Hz tone at the given RMS level (dBFS).
static std::vector<int16_t> tone(double rmsDb, int phase = 0)
{
    const double amp = std::pow(10.0, rmsDb / 20.0) * 32768.0 * std::sqrt(2.0);
    std::vector<int16_t> v(160);
    for (int i = 0; i < 160; ++i)
        v[i] = int16_t(std::lround(amp * std::sin(2.0 * M_PI * 500.0 * double(i + phase) / 8000.0)));
    return v;
}
static double rmsDb(const std::vector<int16_t>& v)
{
    double ss = 0; for (int16_t x : v) ss += double(x) * x;
    return 20.0 * std::log10(std::sqrt(ss / double(v.size())) / 32768.0 + 1e-9);
}
static double run(RxLeveler& L, double inDb, int chunks, float user = 1.0f)
{
    std::vector<int16_t> c;
    for (int i = 0; i < chunks; ++i) { c = tone(inDb); L.process(c.data(), c.size(), user); }
    return rmsDb(c);
}

int main()
{
    std::printf("leveler\n");
    {   // A quiet talker is raised toward the target, within the maximum.
        RxLeveler L; L.reset();
        const double out = run(L, -44.0, 400);
        CHECK(out > -34.0);                              // raised by at least 10 dB
        CHECK(L.gainDb() <= RxLeveler::kMaxGainDb + 0.01f);
    }
    {   // A talker already near the target is left alone.
        RxLeveler L; L.reset();
        const double out = run(L, -20.0, 300);
        CHECK(std::fabs(out + 20.0) < 1.0);
    }
    {   // A loud talker is lowered, and only down to the minimum.
        RxLeveler L; L.reset();
        const double out = run(L, -6.0, 100);
        CHECK(out < -12.0);
        CHECK(L.gainDb() >= RxLeveler::kMinGainDb - 0.01f);
    }
    {   // Noise below the active floor never raises the gain.
        RxLeveler L; L.reset();
        run(L, -62.0, 500);
        CHECK(std::fabs(L.gainDb()) < 0.01f);
    }
    {   // Attack is fast: a loud burst after quiet speech drops the gain within a few chunks.
        RxLeveler L; L.reset();
        run(L, -44.0, 300);
        const float before = L.gainDb();
        run(L, -8.0, 6);
        CHECK(L.gainDb() < before - 8.0f);
    }
    {   // Disabled: only the user gain applies; reset clears the state.
        RxLeveler L; L.reset(); L.setEnabled(false);
        const double out = run(L, -40.0, 100, 2.0f);
        CHECK(std::fabs(out - (-40.0 + 6.02)) < 0.3);
        CHECK(std::fabs(L.gainDb()) < 0.01f);
    }
    {   // Output is held at full scale and counted.
        RxLeveler L; L.reset(); L.setEnabled(false);
        std::vector<int16_t> c(160, 30000);
        L.process(c.data(), c.size(), 1.0f);             // first chunk ramps in; get past it
        c.assign(160, 30000);
        const unsigned lim = L.process(c.data(), c.size(), 2.0f);
        CHECK(lim == 160 && c[100] == 32767);
    }
    {   // No click at a gap: the tail decays from the last sample, the chunk after
        // the gap ramps in from near zero, and the step between samples stays small.
        RxLeveler L; L.reset(); L.setEnabled(false);
        std::vector<int16_t> c = tone(-20.0);
        L.process(c.data(), c.size(), 1.0f);             // first chunk (ramped in)
        CHECK(std::abs(int(c[0])) < 300);                // fade-in, not a hard start
        c = tone(-20.0, 160);
        L.process(c.data(), c.size(), 1.0f);             // steady audio, no ramp
        const int last = c[159];
        int16_t tail[160];
        L.silence(tail, 160);
        CHECK(std::abs(int(tail[0])) <= std::abs(last)); // starts at the last level or below
        CHECK(tail[159] == 0);                           // gone after the 20 ms
        int maxStep = std::abs(int(tail[0]) - last);
        for (int i = 1; i < 160; ++i) maxStep = std::max(maxStep, std::abs(int(tail[i]) - int(tail[i - 1])));
        CHECK(maxStep < 0.12 * std::max(1, std::abs(last)) + 40);   // no jump to zero
        c = tone(-20.0, 320);
        L.process(c.data(), c.size(), 1.0f);             // first chunk after the gap
        CHECK(std::abs(int(c[0])) < 300);
        int16_t tail2[160];
        L.silence(tail2, 160);
        L.silence(tail2, 160);
        bool allZero = true; for (int16_t x : tail2) if (x) allZero = false;
        CHECK(allZero);                                  // a long gap is plain silence
    }
    std::printf("test_rx_leveler: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
