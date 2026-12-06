// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/core/PlaybackBuffer.h
//
// Playback cushion sizes for received audio. YSF packets come every 100 ms
// and keep the long-standing values. DMR audio over the internet arrives in
// bursts (gaps of 200 to 330 ms were seen on BrandMeister), so DMR gets a
// deeper cushion, set by one number: the pre-roll, the audio queued before a
// call starts playing. The other two follow from it in fixed proportion
// (2/7 and 5/7), which gives 100 / 350 / 250 ms at the default 350 ms.
// Free of Qt; tested on its own.

#pragma once

namespace PiDroid {

struct PlaybackBuffer {
    int jitterMs;    // audio kept queued inside the sound-system stream
    int prerollMs;   // queued before a new call starts playing
    int refillMs;    // re-queued after an underrun
};

// Fixed YSF values.
inline PlaybackBuffer ysfPlayback()
{
    return { 80, 200, 120 };
}

// DMR values from the pre-roll, limited to 150..600 ms.
inline PlaybackBuffer dmrPlayback(int prerollMs)
{
    if (prerollMs < 150) prerollMs = 150;
    if (prerollMs > 600) prerollMs = 600;
    return { prerollMs * 2 / 7, prerollMs, prerollMs * 5 / 7 };
}

} // namespace PiDroid
