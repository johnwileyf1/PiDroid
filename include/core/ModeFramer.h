// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/core/ModeFramer.h
//
// ModeFramer -- builds the mode's transmit frames from encoded AMBE frames.
// TxSession talks to this and nothing mode-specific. YsfModeFramer (YSF)
// is the only implementation so far; the DMR (Rewind) one comes later.
//
// One voice packet carries framesPerPacket() consecutive AMBE frames of
// frameBytes() each: YSF 5 x 7 bytes (100 ms), DMR 3 x 9 bytes (60 ms).

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace PiDroid {

class ModeFramer
{
public:
    virtual ~ModeFramer() = default;

    // AMBE frames per voice packet, and bytes per AMBE frame.
    virtual std::size_t framesPerPacket() const = 0;
    virtual std::size_t frameBytes() const = 0;

    // Call once at the start of each PTT press, before buildHeader().
    virtual void startStream() = 0;

    virtual std::vector<uint8_t> buildHeader() = 0;

    // frames: framesPerPacket() * frameBytes() bytes, the AMBE frames in
    // transmit order, back to back. counter: voice packet number, supplied
    // by the caller (YSF uses it to cycle the FICH frame number).
    virtual std::vector<uint8_t> buildVoice(const uint8_t* frames,
                                            uint16_t       counter) = 0;

    virtual std::vector<uint8_t> buildTerminator() = 0;
};

} // namespace PiDroid
