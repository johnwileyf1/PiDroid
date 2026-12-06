// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/vocoder/VocoderProfile.h
//
// VocoderProfile -- the per-mode settings for the DVStick30 (AMBE-3000):
// the three init packets, the decode request header, and the sizes of the
// AMBE frames that go in and out. AMBEEngine reads these instead of
// hard-coding them, so a second mode (DMR) is a second profile, not a second
// engine.
//
// The YSF profile holds the bytes the YSF path has always sent. The DMR
// profile carries the values proven on the DVStick30 (see the AMBE-3000
// protocol reference, Rev 6): DMR rate words, a gain packet that does not
// clip DMR audio, and 9-byte AMBE frames both ways.
// tests/test_vocoder_profile.cpp pins both sets of bytes.

#pragma once

#include <cstddef>
#include <cstdint>

namespace PiDroid {

struct VocoderProfile
{
    const char* name;

    // Init sequence, sent in this order by AMBEEngine::open().
    const uint8_t* reset;   std::size_t resetLen;
    const uint8_t* gain;    std::size_t gainLen;
    const uint8_t* ratep;   std::size_t ratepLen;

    // Decode request = decodeHeader (6 bytes: 61 LEN_HI LEN_LO type 01 id)
    // followed by decodeAmbeBytes of AMBE data.
    const uint8_t* decodeHeader;
    std::size_t    decodeHeaderLen;
    std::size_t    decodeAmbeBytes;

    // Encode reply: the chip returns encodeChipBytes of AMBE after a
    // 3-byte payload prefix. The frame handed to the caller is
    // encodeFrameBytes long; any bytes beyond encodeChipBytes are zero.
    std::size_t encodeChipBytes;
    std::size_t encodeFrameBytes;
};

namespace detail {

// YSF DN (voice mode 2). Values moved unchanged from AMBEEngine.cpp.
inline constexpr uint8_t kYsfReset[6] = {
    0x61, 0x00, 0x02, 0x00, 0x33, 0x31
};
inline constexpr uint8_t kYsfGain[7] = {
    0x61, 0x00, 0x03, 0x00, 0x4B, 0xEF, 0x1E
};
inline constexpr uint8_t kYsfRatep[17] = {
    0x61, 0x00, 0x0D, 0x00, 0x0A,
    0x04, 0x31, 0x07, 0x54,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x70, 0x31
};
inline constexpr uint8_t kYsfDecodeHeader[6] = {
    0x61, 0x00, 0x09, 0x01, 0x01, 0x31
};

// DMR (72-bit frames, 9 AMBE bytes). Verified on the DVStick30.
// Reset is the same packet as YSF. The YSF gain packet (EF 1E) clips DMR audio.
inline constexpr uint8_t kDmrReset[6] = {
    0x61, 0x00, 0x02, 0x00, 0x33, 0x31
};
inline constexpr uint8_t kDmrGain[7] = {
    0x61, 0x00, 0x03, 0x00, 0x4B, 0x00, 0x00
};
inline constexpr uint8_t kDmrRatep[17] = {
    0x61, 0x00, 0x0D, 0x00, 0x0A,
    0x04, 0x31, 0x07, 0x54,
    0x24, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x6F, 0x48
};
inline constexpr uint8_t kDmrDecodeHeader[6] = {
    0x61, 0x00, 0x0B, 0x01, 0x01, 0x48
};

} // namespace detail

inline const VocoderProfile& ysfProfile()
{
    static const VocoderProfile p = {
        "YSF",
        detail::kYsfReset,        sizeof(detail::kYsfReset),
        detail::kYsfGain,         sizeof(detail::kYsfGain),
        detail::kYsfRatep,        sizeof(detail::kYsfRatep),
        detail::kYsfDecodeHeader, sizeof(detail::kYsfDecodeHeader),
        7,   // decodeAmbeBytes: all 49 bits of the DN frame, 7 bytes
        6,   // encodeChipBytes: the chip returns 6 bytes
        7    // encodeFrameBytes: padded with a zero 7th byte (bit 48 = 0)
    };
    return p;
}

inline const VocoderProfile& dmrProfile()
{
    static const VocoderProfile p = {
        "DMR",
        detail::kDmrReset,        sizeof(detail::kDmrReset),
        detail::kDmrGain,         sizeof(detail::kDmrGain),
        detail::kDmrRatep,        sizeof(detail::kDmrRatep),
        detail::kDmrDecodeHeader, sizeof(detail::kDmrDecodeHeader),
        9,   // decodeAmbeBytes: the 9 bytes exactly as the network sends them
        9,   // encodeChipBytes: the chip returns 9 bytes
        9    // encodeFrameBytes: no padding
    };
    return p;
}

} // namespace PiDroid
