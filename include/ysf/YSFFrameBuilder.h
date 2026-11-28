// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

// include/ysf/YSFFrameBuilder.h

#include <cstdint>
#include <string>
#include <vector>

namespace PiDroid {

// ---------------------------------------------------------------------------
// YSFFrameBuilder
//
// Builds 155-byte YSFD frames for transmission to an XLX reflector.
//
// Frame layout (XLX/YSFP protocol):
//
//   Bytes  0..3    "YSFD"                     magic
//   Bytes  4..13   Source callsign            space-padded to 10
//   Bytes 14..23   Source callsign (repeated) space-padded to 10
//   Bytes 24..33   "ALL       "               destination
//   Byte      34   TX frame counter           (txCnt & 0x7f) << 1
//                  Terminator sets LSB:       ((txCnt & 0x7f) << 1) | 1
//   Bytes 35..154  120-byte YSF voice frame
//                    [35..39]  YSF sync  (5 bytes)
//                    [40..64]  FICH      (25 bytes)
//                    [65..154] 5x DV slots (90 bytes)
//
// Three-call API:
//   buildHeader()     → send once at PTT press
//   buildVoiceFrame() → send once per 5 encoded AMBE chunks (100ms)
//   buildTerminator() → send once at PTT release
//
// startStream() resets the internal TX frame counter; call it once per PTT
// press, before buildHeader().
//
// YSF VD Mode 2 packet structure:
//   Each YSFD voice packet contains 5 DV slots.
//   Each slot carries a DIFFERENT 20ms AMBE frame.
//   One packet = 5 consecutive AMBE frames = 100ms of audio.
//   buildVoiceFrame() accepts all 5 AMBE frames at once.
// ---------------------------------------------------------------------------

class YSFFrameBuilder
{
public:
    YSFFrameBuilder(const std::string& callsign,
                    const std::string& target = "ALL       ");

    // Reset the TX frame counter. Call once at the start of each PTT press.
    void startStream();

    // Build a 155-byte YSFD header frame (FI = Header).
    std::vector<uint8_t> buildHeader();

    // Build a 155-byte YSFD voice frame (FI = Communications).
    //
    // ambe5: array of 5 consecutive 7-byte AMBE frames.
    //        ambe5[0] goes into slot 0, ambe5[1] into slot 1, etc.
    //        Each slot carries a different 20ms AMBE frame.
    //        One call = 100ms of audio.
    //
    // frameNumber: increments per voice packet (supplied by caller).
    //              Used to cycle FN field 0..6 in FICH.
    std::vector<uint8_t> buildVoiceFrame(const uint8_t ambe5[5][7],
                                         uint16_t      frameNumber);

    // Build a 155-byte YSFD terminator frame (FI = Terminator).
    std::vector<uint8_t> buildTerminator();

private:
    std::string  m_callsign;   // space-padded to 10 chars
    std::string  m_target;     // space-padded to 10 chars (usually "ALL       ")
    uint8_t      m_txCnt = 0;  // rolling TX frame counter

    // Build the 35-byte YSFD envelope (bytes 0..34).
    void buildEnvelope(std::vector<uint8_t>& frame, bool terminator);

    // Fill the 120-byte YSF frame body (bytes 35..154) with sync + FICH +
    // 5 DV slots, each slot packed with its own 7-byte AMBE payload.
    // ambe5[i] is packed into slot i. Pass nullptr for header/terminator.
    void buildYSFBody(std::vector<uint8_t>& frame,
                      uint8_t               fi,
                      uint8_t               frameNumber,
                      const uint8_t         ambe5[5][7]);

    // Pack 7 bytes of AMBE into an 18-byte YSF DV2 slot.
    void packDV2Slot(const uint8_t* ambe7, uint8_t* slot18);
};

} // namespace PiDroid
