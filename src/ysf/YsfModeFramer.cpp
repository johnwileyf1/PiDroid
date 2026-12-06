// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/ysf/YsfModeFramer.cpp

#include "ysf/YsfModeFramer.h"

#include <cstring>

namespace PiDroid {

YsfModeFramer::YsfModeFramer(const std::string& callsign,
                             const std::string& target)
    : builder_(callsign, target)
{
}

void YsfModeFramer::startStream()
{
    builder_.startStream();
}

std::vector<uint8_t> YsfModeFramer::buildHeader()
{
    return builder_.buildHeader();
}

std::vector<uint8_t> YsfModeFramer::buildVoice(const uint8_t* frames,
                                               uint16_t       counter)
{
    // Back-to-back 5 x 7 bytes in, ambe5[5][7] out, as YSFFrameBuilder wants.
    uint8_t ambe5[5][7];
    std::memcpy(ambe5, frames, sizeof(ambe5));
    return builder_.buildVoiceFrame(ambe5, counter);
}

std::vector<uint8_t> YsfModeFramer::buildTerminator()
{
    return builder_.buildTerminator();
}

} // namespace PiDroid
