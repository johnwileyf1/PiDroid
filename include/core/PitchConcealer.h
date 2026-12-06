// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/core/PitchConcealer.h
//
// Fills the hole left by a lost network packet with a continuation of the
// speech that was just played, instead of silence or a repeated codec frame.
// Free of Qt; tested on its own (tests/test_pitch_concealer.cpp).
//
// Method (the one voice-over-IP phones use for losses up to about 60 ms):
//   1. When a gap starts, find the pitch period T (32..160 samples = 250..50 Hz)
//      of the last 12 ms played, by normalized correlation against the
//      previous 12 ms. The smallest period that scores nearly as well as the
//      best is taken, so a double period is not chosen.
//   2. The last T samples are repeated end to end. The signal carries on from
//      where the speech stopped, with its pitch and tone.
//   3. The copy stays at full level for 10 ms, then fades to nothing by 70 ms,
//      so a long outage does not turn into a buzz.
// The first real chunk after a gap is ramped in by RxLeveler (5 ms).
// Everything works on the audio as played (after the leveler), so the level
// matches what came before.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PiDroid {

class PitchConcealer {
public:
    static constexpr std::size_t kMinPeriod = 32;     // 250 Hz at 8 kHz
    static constexpr std::size_t kMaxPeriod = 160;    // 50 Hz
    static constexpr std::size_t kWindow    = 96;     // 12 ms compared
    static constexpr std::size_t kHistory   = 512;    // samples kept
    static constexpr std::size_t kFullLevel = 80;     // 10 ms at full level
    static constexpr std::size_t kFadeEnd   = 560;    // silent from 70 ms

    // Real audio that was played. Ends any gap in progress.
    void feed(const int16_t* pcm, std::size_t n)
    {
        inGap_ = false;
        hist_.insert(hist_.end(), pcm, pcm + n);
        if (hist_.size() > kHistory)
            hist_.erase(hist_.begin(), hist_.end() - std::ptrdiff_t(kHistory));
    }

    // The next n samples of the gap. Starts a gap when none is open.
    void conceal(int16_t* out, std::size_t n)
    {
        if (!inGap_) startGap();
        for (std::size_t i = 0; i < n; ++i, ++pos_) {
            if (period_ == 0 || pos_ >= kFadeEnd) { out[i] = 0; continue; }
            float g = 1.0f;
            if (pos_ >= kFullLevel)
                g = float(kFadeEnd - pos_) / float(kFadeEnd - kFullLevel);
            out[i] = int16_t(std::lround(float(cycle_[pos_ % period_]) * g));
        }
    }

    // The pitch period chosen for the gap in progress (0 = none).
    std::size_t period() const { return period_; }
    // Last sample played or produced, so a following silence can start from it.
    bool inGap() const { return inGap_; }

private:
    void startGap()
    {
        inGap_  = true;
        pos_    = 0;
        period_ = 0;
        cycle_.clear();
        const std::size_t n = hist_.size();
        if (n < kWindow + kMaxPeriod) return;               // not enough speech yet

        const int16_t* x = hist_.data() + (n - kWindow);   // the last window
        double e0 = 0;
        for (std::size_t i = 0; i < kWindow; ++i) e0 += double(x[i]) * x[i];
        if (e0 < double(kWindow) * 30.0 * 30.0) return;     // near silence: nothing to continue

        std::vector<double> score(kMaxPeriod + 1, 0.0);
        double best = 0.0;
        for (std::size_t T = kMinPeriod; T <= kMaxPeriod; ++T) {
            const int16_t* y = x - T;
            double c = 0, e1 = 0;
            for (std::size_t i = 0; i < kWindow; ++i) { c += double(x[i]) * y[i]; e1 += double(y[i]) * y[i]; }
            score[T] = (e1 > 0 && c > 0) ? c / std::sqrt(e0 * e1) : 0.0;
            best = std::max(best, score[T]);
        }
        std::size_t T = 0;
        for (std::size_t t = kMinPeriod; t <= kMaxPeriod; ++t) {
            const double before = t > kMinPeriod ? score[t - 1] : 0.0;
            const double after  = t < kMaxPeriod ? score[t + 1] : 0.0;
            // a peak (not the shoulder of one), nearly as good as the best
            if (score[t] >= 0.95 * best && score[t] > 0.0 && score[t] >= before && score[t] >= after) { T = t; break; }
        }
        if (T == 0) T = kMinPeriod * 2;                      // no pitch at all: noise-like, any period will do
        period_ = T;
        cycle_.assign(hist_.end() - std::ptrdiff_t(T), hist_.end());
    }

    std::vector<int16_t> hist_;
    std::vector<int16_t> cycle_;
    std::size_t          period_ = 0;
    std::size_t          pos_    = 0;
    bool                 inGap_  = false;
};

} // namespace PiDroid
