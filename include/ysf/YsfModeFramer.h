// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/ysf/YsfModeFramer.h
//
// YsfModeFramer -- the YSF implementation of ModeFramer. It wraps
// YSFFrameBuilder unchanged: 5 AMBE frames of 7 bytes per 155-byte YSFD
// voice frame. Output is byte-for-byte what YSFFrameBuilder produced before
// the mode refactor (pinned by tests/test_ysf_tx_golden).

#pragma once

#include "core/ModeFramer.h"
#include "ysf/YSFFrameBuilder.h"

#include <string>

namespace PiDroid {

class YsfModeFramer : public ModeFramer
{
public:
    explicit YsfModeFramer(const std::string& callsign,
                           const std::string& target = "ALL       ");

    std::size_t framesPerPacket() const override { return 5; }
    std::size_t frameBytes() const override      { return 7; }

    void startStream() override;
    std::vector<uint8_t> buildHeader() override;
    std::vector<uint8_t> buildVoice(const uint8_t* frames,
                                    uint16_t       counter) override;
    std::vector<uint8_t> buildTerminator() override;

private:
    YSFFrameBuilder builder_;
};

} // namespace PiDroid
