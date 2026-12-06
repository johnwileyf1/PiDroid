// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "vocoder/AMBEFramer.h"

#include <algorithm>
#include <utility>

namespace PiDroid {

/*
 * AMBEFramer
 *
 * Parses DVStick30/DVSI response frames from the serial byte stream.
 *
 * DVStick30 RESPONSE frame layout (frames sent FROM the stick TO us):
 *   [0]      0x61        start byte
 *   [1]      len_hi      high byte of payload length
 *   [2]      len_lo      low byte of payload length
 *   [3]      type        packet type (CONFIG=0x00, CHANNEL=0x01, SPEECH=0x02)
 *   [4]      opcode      packet opcode
 *   [5..N]   data        opcode-specific data bytes
 *
 * IMPORTANT: The DVStick30 does NOT append a checksum byte on response frames.
 * Checksums are only used on frames sent TO the stick, not received FROM it.
 *
 * Total frame size = 1 (start) + 2 (length bytes) + 1 (type) + len
 * = 4 + len. The length field counts the bytes AFTER the type byte
 * (AMBE-3000 reference Rev 6, section 2). Using 3 + len would cut the last
 * byte off every reply: harmless for YSF, but it would lose the 9th AMBE
 * byte of a DMR frame.
 * Minimum valid length = 1 (opcode only, no data bytes).
 *
 * The AMBEFrame payload emitted by this framer contains:
 *   [0]      type
 *   [1]      opcode
 *   [2..]    data bytes
 * giving AMBEEngine full visibility of type and opcode.
 */

static constexpr std::size_t MAX_FRAME_LEN = 4096;

AMBEFramer::AMBEFramer()
{
    reset();
}

void AMBEFramer::reset()
{
    buffer_.clear();
    while (!frames_.empty())
        frames_.pop();
}

void AMBEFramer::feed(const uint8_t* data, std::size_t len)
{
    if (!data || len == 0)
        return;

    buffer_.insert(buffer_.end(), data, data + len);
    process();
}

bool AMBEFramer::popFrame(AMBEFrame& out)
{
    if (frames_.empty())
        return false;

    out = frames_.front();
    frames_.pop();
    return true;
}

void AMBEFramer::process()
{
    for (;;) {
        // Minimum frame: start(1) + len_hi(1) + len_lo(1) + type(1) + opcode(1) = 5 bytes
        if (buffer_.size() < 5)
            return;

        // Hunt for start byte 0x61
        auto it = std::find(buffer_.begin(), buffer_.end(),
                            static_cast<uint8_t>(0x61));
        if (it != buffer_.begin()) {
            if (it == buffer_.end()) {
                buffer_.clear();
                return;
            }
            buffer_.erase(buffer_.begin(), it);
        }

        // Re-check minimum after resync
        if (buffer_.size() < 5)
            return;

        uint16_t len = (static_cast<uint16_t>(buffer_[1]) << 8)
                     |  static_cast<uint16_t>(buffer_[2]);

        // Sanity check -- minimum valid len is 1 (opcode; type is extra)
        if (len < 1 || len > MAX_FRAME_LEN) {
            buffer_.erase(buffer_.begin());
            continue;
        }

        // Total frame size: start(1) + len_hi(1) + len_lo(1) + type(1) + len
        std::size_t total = 4 + static_cast<std::size_t>(len);

        if (buffer_.size() < total)
            return;

        // Extract payload: type + opcode + data (starts at buffer_[3])
        AMBEFrame f;
        f.payload.assign(buffer_.begin() + 3, buffer_.begin() + total);
        frames_.push(std::move(f));

        // Consume the complete frame from the buffer
        buffer_.erase(buffer_.begin(), buffer_.begin() + total);
    }
}

} // namespace PiDroid
