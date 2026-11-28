// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

#include <cstddef>
#include <cstdint>
#include <queue>
#include <vector>

namespace PiDroid {

struct AMBEFrame {
    std::vector<uint8_t> payload;
};

class AMBEFramer {
public:
    AMBEFramer();

    // Feed raw bytes from the serial device into the framer.
    void feed(const uint8_t* data, std::size_t len);

    // Pop the next complete frame (returns false if none available).
    bool popFrame(AMBEFrame& out);

    // Reset internal buffers and queued frames.
    void reset();

private:
    void process();

    std::vector<uint8_t> buffer_;
    std::queue<AMBEFrame> frames_;
};

} // namespace PiDroid
