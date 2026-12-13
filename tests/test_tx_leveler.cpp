// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Offline test of the transmit chain (include/core/TxLeveler.h) with
// synthetic, speech-like signals. It checks three things:
//   1. neither hot nor cold: the speech level that reaches the vocoder lands
//      near the ALC target for mic levels from quiet to hot
//   2. no peak ever passes the limiter ceiling (the v3.0.2 hard clip did)
//   3. the high-pass removes rumble and key-up thumps and leaves speech alone
// It prints the old (v3.0.2) and new chains side by side.

#include "core/TxLeveler.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using PiDroid::TxLeveler;

namespace {

constexpr float kFs = 8000.0f;
constexpr double kPi = 3.14159265358979323846;

float dbfs(double rms) { return rms > 0 ? float(20.0 * std::log10(rms / 32768.0)) : -99.0f; }
float lin(float db)    { return 32768.0f * std::pow(10.0f, db / 20.0f); }

// Deterministic noise.
struct Rng {
    unsigned s = 12345u;
    float next() { s = s * 1664525u + 1013904223u; return float((s >> 8) & 0xFFFF) / 32768.0f - 1.0f; }
};

// Speech-like test signal: voiced harmonics (pitch 110-140 Hz, a few
// formant humps), syllables at about 4 per second with pauses, plosive-like
// bursts now and then, and a noise floor. speechRmsDb is the RMS measured
// over the voiced stretches only.
struct Speech {
    std::vector<float> x;
    std::vector<char>  active;     // sample is inside a syllable
};

Speech makeSpeech(float seconds, float speechRmsDb, float noiseDb, bool plosives)
{
    const int n = int(seconds * kFs);
    Speech sp;
    sp.x.assign(n, 0.0f);
    sp.active.assign(n, 0);
    Rng rng;
    double phase = 0.0;
    double sumsq = 0.0; long cnt = 0;
    std::vector<float> v(n, 0.0f);

    for (int i = 0; i < n; ++i) {
        const double t = i / double(kFs);
        // syllable envelope: 4 Hz, 60% duty, with a slow phrase swell
        const double cyc = std::fmod(t * 4.0, 1.0);
        double env = 0.0;
        if (cyc < 0.6) env = 0.5 * (1.0 - std::cos(2.0 * kPi * cyc / 0.6));
        env *= 0.7 + 0.3 * std::sin(2.0 * kPi * t / 3.1);
        const double f0 = 125.0 + 15.0 * std::sin(2.0 * kPi * t * 0.7);
        phase += 2.0 * kPi * f0 / kFs;
        double s = 0.0;
        for (int h = 1; h <= 28; ++h) {
            const double fh = f0 * h;
            if (fh > 3800.0) break;
            // two formant humps near 600 and 1700 Hz
            const double g = std::exp(-std::pow((fh - 600.0) / 350.0, 2.0))
                           + 0.6 * std::exp(-std::pow((fh - 1700.0) / 500.0, 2.0)) + 0.05;
            s += g * std::sin(h * phase) / std::sqrt(double(h));
        }
        v[i] = float(s * env);
        if (env > 0.05) { sp.active[i] = 1; sumsq += double(v[i]) * v[i]; ++cnt; }
    }
    const double rms = std::sqrt(sumsq / std::max<long>(1, cnt));
    const float scale = lin(speechRmsDb) / float(rms);
    for (int i = 0; i < n; ++i) {
        sp.x[i] = v[i] * scale + rng.next() * lin(noiseDb) * 1.7f;
    }
    if (plosives) {
        // a short loud burst (a "p" or a breath pop) about every 1.3 s, 25 dB
        // above the speech level, capped below raw full scale
        for (double t = 0.9; t < seconds - 0.1; t += 1.3) {
            const int i0 = int(t * kFs);
            for (int k = 0; k < 40 && i0 + k < n; ++k) {
                const float a = std::min(32000.0f, lin(speechRmsDb + 17.0f));
                sp.x[i0 + k] += a * std::sin(2.0 * kPi * 450.0 * k / kFs) * (1.0f - k / 40.0f);
            }
        }
    }
    for (float& s : sp.x) s = std::max(-32768.0f, std::min(32767.0f, s));
    return sp;
}

struct Result {
    float speechOutDb;     // RMS over the voiced stretches, settled part
    float sentPeakDb;      // largest sample sent
    unsigned long limited; // samples the limiter (or hard clip) held back
    float rawPeakDb;
};

Result run(const Speech& sp, const TxLeveler::Params& p)
{
    TxLeveler lv; lv.configure(p);
    const int n = int(sp.x.size());
    const int settle = int(3.0f * kFs);          // ignore the first 3 s
    double sumsq = 0; long cnt = 0;
    const int d = lv.limiterDelay();
    std::vector<float> out(n, 0.0f);
    for (int i = 0; i < n; ++i) out[i] = lv.process(sp.x[i]);
    for (int i = settle; i < n; ++i) {
        const int j = i - d;
        if (j < 0 || !sp.active[j]) continue;      // judge the voiced parts
        sumsq += double(out[i]) * out[i]; ++cnt;
    }
    Result r;
    r.speechOutDb = dbfs(std::sqrt(sumsq / std::max<long>(1, cnt)));
    r.sentPeakDb  = dbfs(lv.outPeak());
    r.limited     = lv.limited();
    r.rawPeakDb   = dbfs(lv.rawPeak());
    return r;
}

TxLeveler::Params legacyParams()
{
    TxLeveler::Params p; p.hpf = false; p.limiter = false; return p;
}

int g_fail = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++g_fail; std::printf("  FAIL: "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

} // namespace

int main()
{
    std::printf("TxLeveler offline test\n");
    const TxLeveler::Params np;                  // the new chain, default settings
    const float ceilingDb = np.ceilingDbfs;

    // ---- 1 and 2: level and peaks, quiet to hot, with and without pops ----
    std::printf("\n  mic speech RMS   old chain: speech out / peak out / clipped    new chain: speech out / peak out / limited\n");
    const float mics[] = { -50, -45, -40, -35, -30, -25, -20, -15, -10, -6 };
    for (bool pops : { false, true }) {
        std::printf("  -- %s --\n", pops ? "with plosive pops 17 dB above speech" : "plain speech");
        for (float m : mics) {
            Speech sp = makeSpeech(14.0f, m, -62.0f, pops);
            const Result o = run(sp, legacyParams());
            const Result n = run(sp, np);
            std::printf("  %6.0f dBFS      %6.1f / %6.1f / %-6lu             %6.1f / %6.1f / %-6lu\n",
                        m, o.speechOutDb, o.sentPeakDb, o.limited, n.speechOutDb, n.sentPeakDb, n.limited);

            // The limiter ceiling is a guarantee, at every level.
            CHECK(n.sentPeakDb <= ceilingDb + 0.05f,
                  "mic %.0f%s: sent peak %.2f dBFS is above the ceiling %.1f", m, pops ? " +pops" : "", n.sentPeakDb, ceilingDb);

            // Neither hot nor cold: for mics the ALC has the range for, the
            // speech level lands within 4 dB of the target.
            if (m >= -38.0f && m <= -8.0f) {
                CHECK(std::fabs(n.speechOutDb - np.targetDbfs) <= 4.0f,
                      "mic %.0f%s: speech level %.1f dBFS is not near the %.0f dBFS target",
                      m, pops ? " +pops" : "", n.speechOutDb, np.targetDbfs);
            }
            // Never hot: even with no ALC range left, nothing above the target + 4 dB.
            CHECK(n.speechOutDb <= np.targetDbfs + 4.0f,
                  "mic %.0f%s: speech level %.1f dBFS is hot", m, pops ? " +pops" : "", n.speechOutDb);
        }
    }

    // ---- 2b: the key-up thump. A 40 ms low-frequency thump at the start of an over,
    //          then quiet speech. It must not leave the over hot or push the ALC down for long.
    {
        Speech sp = makeSpeech(10.0f, -35.0f, -62.0f, false);
        for (int k = 0; k < int(0.04f * kFs); ++k)            // 30 Hz thump at -2 dBFS
            sp.x[k] += lin(-2.0f) * std::sin(2.0 * kPi * 30.0 * k / kFs) * (1.0f - k / 320.0f);
        const Result n = run(sp, np);
        const Result o = run(sp, legacyParams());
        std::printf("\n  key-up thump + quiet speech: old speech out %.1f dBFS, new %.1f dBFS (target %.0f)\n",
                    o.speechOutDb, n.speechOutDb, np.targetDbfs);
        CHECK(n.sentPeakDb <= ceilingDb + 0.05f, "thump: sent peak %.2f above ceiling", n.sentPeakDb);
        CHECK(n.speechOutDb >= o.speechOutDb - 0.5f, "thump: new chain is colder than the old one (%.1f vs %.1f)", n.speechOutDb, o.speechOutDb);
    }

    // ---- 3: the high-pass ---------------------------------------------------
    {
        auto toneGain = [&](float hz) {
            TxLeveler lv; lv.configure(np);
            const int n = int(12.0f * kFs);
            double si = 0, so = 0; long c = 0;
            const int d = lv.limiterDelay();
            std::vector<float> out(n);
            for (int i = 0; i < n; ++i) out[i] = lv.process(lin(-30.0f) * 1.4142f * std::sin(2.0 * kPi * hz * i / kFs));
            for (int i = n - 2 * int(kFs); i < n; ++i) {
                const double xi = lin(-30.0f) * 1.4142f * std::sin(2.0 * kPi * hz * (i - d) / kFs);
                si += xi * xi; so += double(out[i]) * out[i]; ++c;
            }
            // the ALC gain is part of the result, so divide it (and the pad) out
            return float(20.0 * std::log10(std::sqrt(so / c) / (std::sqrt(si / c) * np.inputPad * lv.gain())));
        };
        const float g20 = toneGain(20), g50 = toneGain(50), g100 = toneGain(100), g300 = toneGain(300), g1k = toneGain(1000);
        std::printf("\n  high-pass response (dB): 20 Hz %.1f, 50 Hz %.1f, 100 Hz %.1f, 300 Hz %.1f, 1 kHz %.1f\n", g20, g50, g100, g300, g1k);
        CHECK(g20 < -25.0f, "20 Hz only %.1f dB down", g20);
        CHECK(g50 < -10.0f, "50 Hz only %.1f dB down", g50);
        CHECK(std::fabs(g300) < 1.5f, "300 Hz changed by %.1f dB", g300);
        CHECK(std::fabs(g1k) < 0.5f, "1 kHz changed by %.1f dB", g1k);
    }

    // ---- 4: limiter guarantee on hostile input ------------------------------
    {
        Rng rng; rng.s = 777;
        TxLeveler lv; lv.configure(np);
        float worst = 0;
        for (int i = 0; i < int(30 * kFs); ++i) {
            float x = rng.next() * lin(-30.0f);
            if ((i % 977) < 6) x = (rng.next() > 0 ? 1.0f : -1.0f) * 32767.0f;     // full-scale spikes
            if ((i % 20011) < 400) x = 32767.0f * std::sin(i * 0.31f);              // loud burst
            worst = std::max(worst, std::fabs(lv.process(x)));
        }
        std::printf("\n  hostile input (full-scale spikes and bursts): largest sample sent %.2f dBFS (ceiling %.1f)\n", dbfs(worst), ceilingDb);
        CHECK(dbfs(worst) <= ceilingDb + 0.05f, "hostile input passed the ceiling: %.2f dBFS", dbfs(worst));
    }

    // ---- 5: delay and pass-through when nothing needs limiting --------------
    {
        TxLeveler::Params p = np; p.alc = true; p.hpf = false;      // isolate the delay
        TxLeveler lv; lv.configure(p);
        const int d = lv.limiterDelay();
        std::vector<float> out;
        for (int i = 0; i < 200; ++i) out.push_back(lv.process(i == 10 ? 1000.0f : 0.0f));
        int at = -1; for (int i = 0; i < 200; ++i) if (std::fabs(out[i]) > 1.0f) { at = i; break; }
        std::printf("\n  limiter delay: %d samples (%.1f ms); an impulse at 10 emerges at %d\n", d, 1000.0f * d / kFs, at);
        CHECK(at == 10 + d, "impulse emerged at %d, expected %d", at, 10 + d);
    }

    // ---- 6: start of an over. The first second should already be near the target. ----
    {
        std::printf("\n  start of the next over (mic speech RMS: first second out, settled out)\n");
        for (float m : { -35.0f, -25.0f, -12.0f }) {
            TxLeveler lv; lv.configure(np);
            Speech first = makeSpeech(8.0f, m, -62.0f, false);
            for (float x : first.x) lv.process(x);              // the first over
            lv.reset(true);                                      // PTT released, pressed again
            Speech sp = makeSpeech(6.0f, m, -62.0f, false);
            const int d = lv.limiterDelay();
            std::vector<float> out(sp.x.size());
            for (size_t i = 0; i < sp.x.size(); ++i) out[i] = lv.process(sp.x[i]);
            auto rmsOver = [&](int a, int b) {
                double ss = 0; long c = 0;
                for (int i = a; i < b; ++i) { const int j = i - d; if (j >= 0 && sp.active[j]) { ss += double(out[i]) * out[i]; ++c; } }
                return dbfs(std::sqrt(ss / std::max<long>(1, c)));
            };
            const float f1 = rmsOver(0, int(1.0f * kFs)), set = rmsOver(int(3 * kFs), int(6 * kFs));
            // the same, starting cold (gain reset) for comparison
            TxLeveler lc; lc.configure(np);
            std::vector<float> oc(sp.x.size());
            for (size_t i = 0; i < sp.x.size(); ++i) oc[i] = lc.process(sp.x[i]);
            double ss = 0; long c = 0;
            for (int i = 0; i < int(kFs); ++i) { const int j = i - d; if (j >= 0 && sp.active[j]) { ss += double(oc[i]) * oc[i]; ++c; } }
            std::printf("  %6.0f dBFS     carried gain: %6.1f / %6.1f      reset to 0 dB: %6.1f\n", m, f1, set, dbfs(std::sqrt(ss / std::max<long>(1, c))));
            CHECK(std::fabs(f1 - set) <= 3.0f, "mic %.0f: first second %.1f vs settled %.1f", m, f1, set);
        }
    }

    if (g_fail) { std::printf("\n%d check(s) FAILED\n", g_fail); return 1; }
    std::printf("\nAll checks passed\n");
    return 0;
}
