// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// tests/test_pitch_concealer.cpp
// Pins core/PitchConcealer.h on a synthetic voiced signal: the pitch period is
// found, the continuation is much closer to the lost speech than silence is,
// it fades out for long gaps, and it stays quiet when there is nothing to
// continue. Perceived quality is judged on air; this checks the mechanics.

#include "core/PitchConcealer.h"

#include <cmath>
#include <cstdio>
#include <vector>

using PiDroid::PitchConcealer;

static int g_checks = 0, g_failed = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_failed; \
    std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// A voiced-like signal: a fundamental with its harmonics (period samples long).
static std::vector<int16_t> voiced(std::size_t period, std::size_t n, double rms = 3000.0)
{
    std::vector<double> d(n);
    double ss = 0;
    for (std::size_t i = 0; i < n; ++i) {
        double v = 0;
        for (int h = 1; h <= 8; ++h)
            v += std::sin(2.0 * M_PI * double(h) * double(i) / double(period) + 0.3 * h) / h;
        d[i] = v; ss += v * v;
    }
    const double k = rms / std::sqrt(ss / double(n));
    std::vector<int16_t> out(n);
    for (std::size_t i = 0; i < n; ++i) out[i] = int16_t(std::lround(d[i] * k));
    return out;
}
static double energy(const int16_t* x, std::size_t n)
{ double s = 0; for (std::size_t i = 0; i < n; ++i) s += double(x[i]) * x[i]; return s; }

int main()
{
    std::printf("pitch concealer\n");
    const std::size_t kHistN = 400, kGap = 480;

    for (std::size_t period : {64u, 40u, 80u, 100u}) {
        const std::vector<int16_t> sig = voiced(period, kHistN + kGap);
        PitchConcealer pc;
        pc.feed(sig.data(), kHistN);
        std::vector<int16_t> y(kGap);
        pc.conceal(y.data(), kGap);
        CHECK(pc.period() == period);

        double errPlc = 0, errSil = 0;
        for (std::size_t i = 0; i < kGap; ++i) {
            const double d = double(y[i]) - double(sig[kHistN + i]);
            errPlc += d * d;
            errSil += double(sig[kHistN + i]) * sig[kHistN + i];
        }
        CHECK(errPlc < 0.6 * errSil);                       // far closer to the lost speech than silence is
        double errHead = 0, enHead = energy(sig.data() + kHistN, 80);
        for (std::size_t i = 0; i < 80; ++i) {
            const double d = double(y[i]) - double(sig[kHistN + i]);
            errHead += d * d;
        }
        CHECK(errHead < 0.02 * enHead);                     // the first 10 ms carries straight on
        CHECK(std::abs(int(y[0]) - int(sig[kHistN])) < 300); // no jump at the join
    }

    {   // Fade: full level for 10 ms, quiet by the end of the gap, zero from 70 ms.
        const std::vector<int16_t> sig = voiced(64, 600);
        PitchConcealer pc; pc.feed(sig.data(), 600);
        std::vector<int16_t> y(640);
        pc.conceal(y.data(), 640);
        CHECK(energy(&y[0], 64) > 0.5 * energy(sig.data() + 536, 64));   // first period at (nearly) full level
        CHECK(energy(&y[400], 64) < 0.25 * energy(&y[0], 64));           // fading
        bool tailZero = true;
        for (std::size_t i = 560; i < 640; ++i) if (y[i] != 0) tailZero = false;
        CHECK(tailZero);
    }
    {   // The same result in chunks of 160 as in one go (a gap spans several 20 ms chunks).
        const std::vector<int16_t> sig = voiced(64, 500);
        PitchConcealer a, b;
        a.feed(sig.data(), 500); b.feed(sig.data(), 500);
        std::vector<int16_t> ya(480), yb(480);
        a.conceal(ya.data(), 480);
        for (int c = 0; c < 3; ++c) b.conceal(&yb[c * 160], 160);
        CHECK(ya == yb);
    }
    {   // Real audio between gaps starts a fresh gap with a fresh pitch.
        const std::vector<int16_t> s1 = voiced(64, 500), s2 = voiced(40, 500);
        PitchConcealer pc; std::vector<int16_t> y(160);
        pc.feed(s1.data(), 500); pc.conceal(y.data(), 160);
        CHECK(pc.period() == 64 && pc.inGap());
        pc.feed(s2.data(), 500);
        CHECK(!pc.inGap());
        pc.conceal(y.data(), 160);
        CHECK(pc.period() == 40);
    }
    {   // Not enough speech played yet, or only silence: nothing to continue.
        PitchConcealer pc; std::vector<int16_t> y(160, 7);
        const std::vector<int16_t> few = voiced(64, 100);
        pc.feed(few.data(), few.size());
        pc.conceal(y.data(), 160);
        bool allZero = true; for (int16_t v : y) if (v) allZero = false;
        CHECK(allZero && pc.period() == 0);

        PitchConcealer q; std::vector<int16_t> quiet(600, 3), z(160, 7);
        q.feed(quiet.data(), quiet.size());
        q.conceal(z.data(), 160);
        allZero = true; for (int16_t v : z) if (v) allZero = false;
        CHECK(allZero);
    }
    {   // Noise-like speech (no pitch): still gives something bounded, never louder than the input.
        std::vector<int16_t> noise(600); unsigned r = 12345;
        for (auto& v : noise) { r = r * 1103515245u + 12345u; v = int16_t(int((r >> 16) & 0x1FFF) - 4096); }
        PitchConcealer pc; pc.feed(noise.data(), noise.size());
        std::vector<int16_t> y(480); pc.conceal(y.data(), 480);
        int peakIn = 0, peakOut = 0;
        for (int16_t v : noise) peakIn = std::max(peakIn, std::abs(int(v)));
        for (int16_t v : y)     peakOut = std::max(peakOut, std::abs(int(v)));
        CHECK(peakOut <= peakIn);
    }
    std::printf("test_pitch_concealer: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
