// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/core/PcmGain.h
//
// Software volume for decoded audio. DMR audio comes off the DVStick30 quieter
// than YSF audio, so the receive path can raise it by a set number of dB. A
// sample that would pass full scale is held at the limit and counted, so the
// log shows whether the gain is too high. Free of Qt; tested on its own.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace PiDroid {

// dB to a linear factor: 0 dB = 1.0, +6 dB = about 2.0.
inline float dbToLinear(int db)
{
    return std::pow(10.0f, float(db) / 20.0f);
}

// Scale n samples in place. Returns how many were held at full scale.
inline unsigned applyGain(int16_t* pcm, std::size_t n, float gain)
{
    unsigned limited = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const float v = float(pcm[i]) * gain;
        if (v > 32767.0f) {
            pcm[i] = 32767;
            ++limited;
        } else if (v < -32768.0f) {
            pcm[i] = -32768;
            ++limited;
        } else {
            pcm[i] = int16_t(std::lround(v));
        }
    }
    return limited;
}

} // namespace PiDroid
