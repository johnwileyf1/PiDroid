// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/core/RxLeveler.h
//
// Receive audio leveling and gap edges, for the decode thread. Free of Qt;
// tested on its own (tests/test_rx_leveler.cpp).
//
// Talkers reach the Pi at very different levels (about 60 dB apart on
// BrandMeister), so a fixed gain leaves some of them soft and lets others hit
// the limiter. The leveler follows the loudest 20 ms of speech: it lowers the
// gain quickly when audio is loud and raises it slowly when audio is quiet, so
// the speech peaks settle near the target. Pauses and noise below the active
// floor never raise the gain, so the hiss is not pumped up between words.
// The gain is moved smoothly across each chunk (no zipper noise).
//
// Gap edges: a lost packet is played as silence. A hard cut from a waveform to
// zero clicks, and so does a hard start, so the audio before a gap decays
// over about 3 ms and the first chunk after a gap ramps in over 5 ms.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace PiDroid {

class RxLeveler {
public:
    static constexpr float kTargetDb   = -20.0f;  // loudest chunks (20 ms RMS), after the user gain
    static constexpr float kActiveDb   = -52.0f;  // quieter chunks never raise the gain
    static constexpr float kMinGainDb  =  -9.0f;
    static constexpr float kMaxGainDb  = +12.0f;
    static constexpr float kAttack     = 0.35f;   // per 20 ms chunk, gain going down
    static constexpr float kRelease    = 0.03f;   // per 20 ms chunk, gain going up (about 0.7 s)
    static constexpr std::size_t kFadeInSamples = 40;     // 5 ms at 8 kHz
    static constexpr float       kTailDecay     = 0.90f;  // per sample, about 3 ms to fade

    void setEnabled(bool on) { enabled_ = on; }
    bool enabled() const     { return enabled_; }

    // New stream: start from 0 dB and ramp in the first chunk.
    void reset() { gainDb_ = 0.0f; fadeIn_ = true; last_ = 0; }

    float gainDb() const { return gainDb_; }

    // Level one chunk of chip output and apply userGain * leveler gain in
    // place. Returns how many samples were held at full scale.
    unsigned process(int16_t* pcm, std::size_t n, float userGain)
    {
        if (n == 0) return 0;

        float prevLin = std::pow(10.0f, gainDb_ / 20.0f);
        if (enabled_) {
            double ss = 0.0;
            for (std::size_t i = 0; i < n; ++i) ss += double(pcm[i]) * double(pcm[i]);
            const double rms = std::sqrt(ss / double(n)) * double(userGain);
            const float  db  = float(20.0 * std::log10(rms / 32768.0 + 1e-9));
            if (db > kActiveDb) {
                float want = kTargetDb - db;
                if (want < kMinGainDb) want = kMinGainDb;
                if (want > kMaxGainDb) want = kMaxGainDb;
                gainDb_ += (want - gainDb_) * (want < gainDb_ ? kAttack : kRelease);
            }
        }
        const float newLin = std::pow(10.0f, gainDb_ / 20.0f);

        unsigned limited = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const float t = float(i + 1) / float(n);
            float g = userGain * (prevLin + (newLin - prevLin) * t);
            if (fadeIn_ && i < kFadeInSamples)
                g *= float(i + 1) / float(kFadeInSamples);
            const float v = float(pcm[i]) * g;
            if (v > 32767.0f)       { pcm[i] = 32767;  ++limited; }
            else if (v < -32768.0f) { pcm[i] = -32768; ++limited; }
            else                    pcm[i] = int16_t(std::lround(v));
        }
        fadeIn_ = false;
        last_   = pcm[n - 1];
        return limited;
    }

    // One chunk of concealed gap (silence). Starts from the last sample played
    // and decays to zero, so there is no click. Arms the fade-in of the next
    // real chunk.
    void silence(int16_t* out, std::size_t n)
    {
        float v = float(last_);
        for (std::size_t i = 0; i < n; ++i) {
            v *= kTailDecay;
            out[i] = int16_t(std::lround(v));
        }
        last_   = 0;
        fadeIn_ = true;
    }

    // A chunk was produced by the concealer: the next real chunk ramps in, and a
    // silence after it starts from the last sample played.
    void afterConcealed(int16_t lastSample) { last_ = lastSample; fadeIn_ = true; }

private:
    bool    enabled_ = true;
    float   gainDb_  = 0.0f;
    bool    fadeIn_  = true;
    int16_t last_    = 0;
};

} // namespace PiDroid
