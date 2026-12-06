// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/dmr/RewindPacket.h
//
// Rewind packet layout for the BrandMeister Open DMR Terminal Protocol:
// build and parse the 18-byte header and the login-phase payloads.
// No Qt, no sockets, no state, so it can be tested on any machine.
//
// Layouts follow the BrandMeister Open DMR Terminal protocol: header and
// KEEP_ALIVE, CHALLENGE reply, AUTHENTICATION, SUBSCRIPTION and CLOSE, as
// seen on the wire and in the example client.
// All multi-byte values are little-endian.
//
// The SHA-256 digest is NOT computed here (DmrNetwork does it with Qt);
// buildAuthentication() takes the finished 32 bytes.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace PiDroid {
namespace Rewind {

constexpr std::size_t kHeaderSize = 18;
constexpr std::size_t kDigestSize = 32;

// Header field offsets: signature 0..7, type 8, flags 10, sequence 12, length 16.
constexpr char kSignature[8] = {'R', 'E', 'W', 'I', 'N', 'D', '0', '1'};

enum Type : uint16_t {
    kKeepAlive      = 0x0000,
    kClose          = 0x0001,
    kChallenge      = 0x0002,
    kAuthentication = 0x0003,
    kConfiguration  = 0x0900,
    kSubscription   = 0x0901,
    kVoiceHeader    = 0x0911,
    kVoiceTerminator = 0x0912,
    kAudioFrame     = 0x0920,
    kEmbeddedData   = 0x0927
};

enum Flags : uint16_t {
    kFlagNone     = 0x0000,
    kFlagRealTime = 0x0001
};

constexpr uint8_t  kServiceOpenTerminal = 0x21;
constexpr uint32_t kSubscribeGroupVoice = 7;

struct Header {
    uint16_t type     = 0;
    uint16_t flags    = 0;
    uint32_t sequence = 0;
    uint16_t length   = 0;   // payload bytes, as stated in the header
};

namespace detail {
inline void put16(std::vector<uint8_t>& v, uint16_t x) {
    v.push_back(uint8_t(x & 0xFF));
    v.push_back(uint8_t((x >> 8) & 0xFF));
}
inline void put32(std::vector<uint8_t>& v, uint32_t x) {
    for (int i = 0; i < 4; ++i) v.push_back(uint8_t((x >> (8 * i)) & 0xFF));
}
inline uint16_t get16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
inline uint32_t get32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
}  // namespace detail

// Header plus payload. Payload longer than 65535 bytes is cut (cannot happen
// with the messages built below).
inline std::vector<uint8_t> build(uint16_t type, uint16_t flags, uint32_t sequence,
                                  const uint8_t* payload, std::size_t payloadLen)
{
    if (payloadLen > 0xFFFF) payloadLen = 0xFFFF;
    std::vector<uint8_t> p;
    p.reserve(kHeaderSize + payloadLen);
    p.insert(p.end(), kSignature, kSignature + 8);
    detail::put16(p, type);
    detail::put16(p, flags);
    detail::put32(p, sequence);
    detail::put16(p, uint16_t(payloadLen));
    if (payload && payloadLen) p.insert(p.end(), payload, payload + payloadLen);
    return p;
}

// Accepts a datagram only if it starts with the signature, is at least 18
// bytes, and the stated payload length fits inside it. On success, `payload`
// points into `data` (valid while `data` is) and h.length bytes follow it.
inline bool parse(const uint8_t* data, std::size_t len, Header& h, const uint8_t*& payload)
{
    if (!data || len < kHeaderSize) return false;
    if (std::memcmp(data, kSignature, 8) != 0) return false;
    Header t;
    t.type     = detail::get16(data + 8);
    t.flags    = detail::get16(data + 10);
    t.sequence = detail::get32(data + 12);
    t.length   = detail::get16(data + 16);
    if (std::size_t(t.length) > len - kHeaderSize) return false;
    h = t;
    payload = data + kHeaderSize;
    return true;
}

// KEEP_ALIVE: DMR ID (4, LE), service (1), description (UTF-8, no terminator).
inline std::vector<uint8_t> buildKeepAlive(uint32_t sequence, uint32_t dmrId,
                                           const std::string& description)
{
    std::vector<uint8_t> pl;
    detail::put32(pl, dmrId);
    pl.push_back(kServiceOpenTerminal);
    pl.insert(pl.end(), description.begin(), description.end());
    return build(kKeepAlive, kFlagNone, sequence, pl.data(), pl.size());
}

// AUTHENTICATION: the 32-byte SHA-256 of (challenge bytes + password bytes).
inline std::vector<uint8_t> buildAuthentication(uint32_t sequence, const uint8_t digest[kDigestSize])
{
    return build(kAuthentication, kFlagNone, sequence, digest, kDigestSize);
}

// SUBSCRIPTION: type (4, LE) then destination ID (4, LE).
inline std::vector<uint8_t> buildSubscription(uint32_t sequence, uint32_t subType, uint32_t id)
{
    std::vector<uint8_t> pl;
    detail::put32(pl, subType);
    detail::put32(pl, id);
    return build(kSubscription, kFlagNone, sequence, pl.data(), pl.size());
}

// CLOSE: no payload.
inline std::vector<uint8_t> buildClose(uint32_t sequence)
{
    return build(kClose, kFlagNone, sequence, nullptr, 0);
}

}  // namespace Rewind
}  // namespace PiDroid
