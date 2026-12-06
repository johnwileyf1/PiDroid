// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/dmr/DmrModeFramer.h
//
// DmrModeFramer -- the DMR (BrandMeister Rewind terminal) implementation of
// ModeFramer. No Qt. What it builds is what the example client sends
// (BrandMeister Open DMR Terminal protocol, example client):
//
//   voice header : type 0x0911, 12-byte link-control (LC) record
//   voice        : type 0x0920, 27 bytes = three 9-byte AMBE frames (60 ms)
//   terminator   : type 0x0912, empty (the example) or the LC record
//
// LC record: FLCO (0 group, 3 private), feature ID 0, service options 0,
// destination 3 bytes big-endian, source 3 bytes big-endian, CRC 3 bytes of
// zero (the server fills the CRC in: the headers it sends us carry one).
//
// The framer does not know the Rewind sequence counter or the socket. Each
// frame it returns is a "TX frame": the 16-bit Rewind type, little-endian,
// then the payload. DmrNetwork::sendFrame() wraps it in the 18-byte Rewind
// header (real-time flag, real-time sequence number) and sends it; for a
// voice header it sends three copies, as the server does for received calls.

#pragma once

#include "core/ModeFramer.h"
#include "dmr/RewindPacket.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace PiDroid {

// "TX frame" helpers shared by the framer and DmrNetwork.
namespace DmrTx {

inline std::vector<uint8_t> makeFrame(uint16_t type, const uint8_t* payload, std::size_t n)
{
    std::vector<uint8_t> f;
    f.reserve(2 + n);
    f.push_back(uint8_t(type & 0xFF));
    f.push_back(uint8_t((type >> 8) & 0xFF));
    if (payload && n) f.insert(f.end(), payload, payload + n);
    return f;
}

// False if the frame is shorter than its 2-byte type.
inline bool splitFrame(const uint8_t* data, std::size_t len,
                       uint16_t& type, const uint8_t*& payload, std::size_t& payloadLen)
{
    if (!data || len < 2) return false;
    type       = uint16_t(data[0] | (data[1] << 8));
    payload    = data + 2;
    payloadLen = len - 2;
    return true;
}

constexpr uint32_t kParrotId = 9990;    // BrandMeister Parrot: a private call

} // namespace DmrTx

class DmrModeFramer : public ModeFramer
{
public:
    // dst: the talkgroup (group call) or, with privateCall, the called ID.
    DmrModeFramer(uint32_t srcId, uint32_t dstId, bool privateCall = false,
                  bool terminatorCarriesLc = false)
        : src_(srcId), dst_(dstId), private_(privateCall), termLc_(terminatorCarriesLc) {}

    // The Parrot is called as a private call; everything else is a group call.
    static bool isPrivateTarget(uint32_t dst) { return dst == DmrTx::kParrotId; }

    std::size_t framesPerPacket() const override { return 3; }
    std::size_t frameBytes() const override      { return 9; }

    void startStream() override {}

    std::vector<uint8_t> buildHeader() override
    {
        const std::vector<uint8_t> lc = lcRecord();
        return DmrTx::makeFrame(Rewind::kVoiceHeader, lc.data(), lc.size());
    }

    // frames: 3 x 9 bytes. The counter is not used (DMR has no frame number).
    std::vector<uint8_t> buildVoice(const uint8_t* frames, uint16_t /*counter*/) override
    {
        return DmrTx::makeFrame(Rewind::kAudioFrame, frames, framesPerPacket() * frameBytes());
    }

    std::vector<uint8_t> buildTerminator() override
    {
        if (termLc_) {
            const std::vector<uint8_t> lc = lcRecord();
            return DmrTx::makeFrame(Rewind::kVoiceTerminator, lc.data(), lc.size());
        }
        return DmrTx::makeFrame(Rewind::kVoiceTerminator, nullptr, 0);
    }

    std::vector<uint8_t> lcRecord() const
    {
        std::vector<uint8_t> p(12, 0);
        p[0] = private_ ? 0x03 : 0x00;
        p[3] = uint8_t(dst_ >> 16); p[4] = uint8_t(dst_ >> 8); p[5] = uint8_t(dst_);
        p[6] = uint8_t(src_ >> 16); p[7] = uint8_t(src_ >> 8); p[8] = uint8_t(src_);
        return p;
    }

    uint32_t source() const      { return src_; }
    uint32_t destination() const { return dst_; }
    bool     isPrivate() const   { return private_; }

private:
    uint32_t src_;
    uint32_t dst_;
    bool     private_;
    bool     termLc_;
};

} // namespace PiDroid
