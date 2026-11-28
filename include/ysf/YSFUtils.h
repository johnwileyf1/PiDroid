// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
#include <cstdint>
namespace PiDroid {
class YSFUtils {
public:
    // Decode: extract 7-byte AMBE from an 18-byte YSF DV2 slot (RX path)
    static void DecodeVD2Vch(const uint8_t* slotData, uint8_t* ambe7);

    // Encode: pack 7-byte AMBE into an 18-byte YSF DV2 slot (TX path)
    static void EncodeVD2Vch(const uint8_t* ambe7, uint8_t* slotData);
};
} // namespace PiDroid
