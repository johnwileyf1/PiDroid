// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/dmr/DmrRxDecoder.h
//
// DmrRxDecoder -- turns the media packets a BrandMeister terminal server sends
// (voice header 0x0911, audio 0x0920, terminator 0x0912, embedded talker-alias
// block 0x0927) into plain events: CallStart, Frame (one 9-byte AMBE frame),
// CallEnd, Alias and Gap. No Qt, no sockets, no clock: the caller passes the
// time in milliseconds. DmrNetwork (Qt) feeds it and turns events into signals.
//
// Layouts (BrandMeister Open DMR Terminal protocol, as captured):
//   header / terminator payload, 12 bytes: FLCO (low 6 bits of byte 0), FID,
//     service options, destination ID (3 bytes, big-endian), source ID
//     (3 bytes, big-endian), 3 CRC bytes (ignored);
//   audio payload, 27 bytes: three 9-byte AMBE frames, 60 ms in all;
//   embedded data payload, 9 bytes: block number 4 to 7, a zero byte, then 7
//     data bytes. Blocks 4 to 7 together are the talker alias: the first data
//     byte holds the text format (top 2 bits: 1 = 8-bit, 2 = UTF-8,
//     3 = UTF-16BE; 0 = 7-bit packed, not decoded) and the character count
//     (next 5 bits); the text follows.
//
// Behaviour:
//   - The server sends the header three times: copies are ignored.
//   - Audio with no header before it starts an "implicit" call with IDs 0.
//   - A header for a different source or destination ends the current call
//     (timedOut = true, no terminator was seen) and starts a new one.
//   - A call with no packet for callTimeoutMs ends by tick() (timedOut).
//     The 2 s default is [assumed]: the longest stall seen in captures is 0.7 s.
//   - Real-time sequence numbers (header, audio, terminator) are checked for
//     gaps. A small forward jump gives a Gap event (the number of packets
//     lost, 3 frames each for audio). A backward or huge jump is a counter
//     restart and is silently resynchronised.
//   - A Gap carries audioGap = true only when it is a hole in the audio of the
//     call in progress: the packet that revealed it is an audio packet, a call
//     is open and audio of that call has already arrived. A hole revealed by a
//     header or a terminator, or by audio with no call open, is lost header
//     copies or a lost terminator between two calls: there is no audio to
//     fill, so the receiver must not conceal it.
//   - The alias often arrives just BEFORE the header of its call, so Alias
//     events are independent of the call state. The same text is reported
//     once until the next CallEnd.

#pragma once

#include "dmr/RewindPacket.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace PiDroid {

class DmrRxDecoder
{
public:
    struct Event {
        enum Kind { CallStart, Frame, CallEnd, Alias, Gap };
        Kind     kind = CallStart;
        uint32_t src = 0;            // CallStart, CallEnd
        uint32_t dst = 0;            // CallStart, CallEnd
        uint8_t  flco = 0;           // CallStart: 0 = group call, 3 = private call
        bool     implicit = false;   // CallStart: no header was seen
        bool     timedOut = false;   // CallEnd: no terminator was seen
        uint8_t  frame[9] = {0};     // Frame
        uint32_t lost = 0;           // Gap: real-time packets missing just before this point
        bool     audioGap = false;   // Gap: a hole in the audio of the call in progress (see above)
        std::string text;            // Alias, UTF-8
    };

    explicit DmrRxDecoder(uint32_t callTimeoutMs = 2000) : callTimeoutMs_(callTimeoutMs) {}

    // One datagram that already parsed as Rewind. Returns true if the type is
    // one this decoder handles (header, audio, terminator, embedded data).
    bool feed(const Rewind::Header& h, const uint8_t* payload, uint64_t nowMs)
    {
        switch (h.type) {
        case Rewind::kVoiceHeader:
        case Rewind::kAudioFrame:
        case Rewind::kVoiceTerminator:
            trackSequence(h.sequence,
                          h.type == Rewind::kAudioFrame && inCall_ && callAudio_ > 0);
            break;
        case Rewind::kEmbeddedData:
            onEmbedded(payload, h.length);
            return true;
        default:
            return false;
        }

        if (h.type == Rewind::kVoiceHeader)        onHeader(payload, h.length, nowMs);
        else if (h.type == Rewind::kAudioFrame)    onAudio(payload, h.length, nowMs);
        else                                       onTerminator(nowMs);
        return true;
    }

    // Call regularly (every 50 ms or so) so a call that never terminates ends.
    void tick(uint64_t nowMs)
    {
        if (inCall_ && nowMs - lastRx_ > callTimeoutMs_) { endCall(true); aliasHave_ = 0; }
    }

    // Forget everything (new connection: the server's counters start over).
    void reset()
    {
        inCall_ = false;
        haveSeq_ = false;
        aliasHave_ = 0;
        lastAlias_.clear();
        events_.clear();
    }

    std::vector<Event> takeEvents()
    {
        std::vector<Event> r;
        r.swap(events_);
        return r;
    }

    bool     inCall() const        { return inCall_; }
    uint32_t currentSrc() const    { return src_; }
    uint32_t currentDst() const    { return dst_; }
    uint32_t lostPackets() const   { return lost_; }
    uint32_t resyncs() const       { return resyncs_; }
    uint32_t malformed() const     { return malformed_; }
    uint32_t calls() const         { return calls_; }
    uint32_t framesOut() const     { return frames_; }

private:
    static uint32_t be24(const uint8_t* p)
    {
        return (uint32_t(p[0]) << 16) | (uint32_t(p[1]) << 8) | uint32_t(p[2]);
    }

    void trackSequence(uint32_t seq, bool inCallAudio)
    {
        if (haveSeq_) {
            const uint32_t diff = seq - (lastSeq_ + 1);     // wraps correctly at 2^32
            if (diff != 0) {
                if (diff < 1000) {
                    Event e; e.kind = Event::Gap; e.lost = diff; e.audioGap = inCallAudio;
                    events_.push_back(e);
                    lost_ += diff;
                } else {
                    ++resyncs_;
                }
            }
        }
        lastSeq_ = seq;
        haveSeq_ = true;
    }

    void startCall(uint32_t src, uint32_t dst, uint8_t flco, bool implicit, uint64_t now)
    {
        inCall_ = true;
        callAudio_ = 0;
        src_ = src; dst_ = dst; flco_ = flco; implicit_ = implicit;
        lastRx_ = now;
        ++calls_;
        Event e; e.kind = Event::CallStart;
        e.src = src; e.dst = dst; e.flco = flco; e.implicit = implicit;
        events_.push_back(e);
    }

    void endCall(bool timedOut)
    {
        if (!inCall_) return;
        Event e; e.kind = Event::CallEnd;
        e.src = src_; e.dst = dst_; e.flco = flco_; e.timedOut = timedOut;
        events_.push_back(e);
        inCall_ = false;
        lastAlias_.clear();       // the next call may carry the same alias again
    }

    void onHeader(const uint8_t* pl, uint16_t len, uint64_t now)
    {
        if (len < 9) { ++malformed_; return; }
        const uint8_t  flco = pl[0] & 0x3F;
        const uint32_t dst = be24(pl + 3);
        const uint32_t src = be24(pl + 6);
        if (inCall_) {
            if (!implicit_ && src == src_ && dst == dst_) { lastRx_ = now; return; }   // repeat copy
            endCall(true);
        }
        startCall(src, dst, flco, false, now);
    }

    void onAudio(const uint8_t* pl, uint16_t len, uint64_t now)
    {
        if (len != 27) { ++malformed_; return; }
        if (!inCall_) startCall(0, 0, 0, true, now);
        lastRx_ = now;
        ++callAudio_;
        for (int i = 0; i < 3; ++i) {
            Event e; e.kind = Event::Frame;
            std::memcpy(e.frame, pl + 9 * i, 9);
            events_.push_back(e);
            ++frames_;
        }
    }

    void onTerminator(uint64_t now)
    {
        if (!inCall_) return;
        lastRx_ = now;
        endCall(false);
        aliasHave_ = 0;           // blocks of this call's alias must not leak into the next
    }

    // ---- talker alias --------------------------------------------------
    void onEmbedded(const uint8_t* pl, uint16_t len)
    {
        if (len != 9) { ++malformed_; return; }
        const uint8_t blk = pl[0] & 0x3F;
        if (blk < 4 || blk > 7) { ++malformed_; return; }
        if (blk == 4) aliasHave_ = 0;                       // a new alias starts
        std::memcpy(aliasData_ + 7 * (blk - 4), pl + 2, 7);
        aliasHave_ |= uint8_t(1u << (blk - 4));
        tryAlias();
    }

    static void putUtf8(std::string& s, uint32_t cp)
    {
        if (cp < 0x80)        { s += char(cp); }
        else if (cp < 0x800)  { s += char(0xC0 | (cp >> 6)); s += char(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000){ s += char(0xE0 | (cp >> 12)); s += char(0x80 | ((cp >> 6) & 0x3F));
                                s += char(0x80 | (cp & 0x3F)); }
        else                  { s += char(0xF0 | (cp >> 18)); s += char(0x80 | ((cp >> 12) & 0x3F));
                                s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
    }

    void tryAlias()
    {
        if (!(aliasHave_ & 1)) return;
        const uint8_t h = aliasData_[0];
        const unsigned fmt = h >> 6;
        const unsigned ln = (h >> 1) & 0x1F;
        if (fmt == 0 || ln == 0) return;                    // 7-bit packed is not decoded
        std::size_t need = 1 + (fmt == 3 ? 2 * ln : ln);
        if (need > 28) need = 28;
        const std::size_t nblk = (need + 6) / 7;
        for (std::size_t i = 0; i < nblk; ++i)
            if (!(aliasHave_ & (1u << i))) return;

        const uint8_t* body = aliasData_ + 1;
        const std::size_t bodyLen = need - 1;
        std::string text;
        if (fmt == 3) {
            for (std::size_t i = 0; i + 1 < bodyLen; i += 2) {
                uint32_t u = (uint32_t(body[i]) << 8) | body[i + 1];
                if (u >= 0xD800 && u < 0xDC00 && i + 3 < bodyLen) {
                    const uint32_t l = (uint32_t(body[i + 2]) << 8) | body[i + 3];
                    if (l >= 0xDC00 && l < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00); i += 2; }
                    else u = '?';
                } else if (u >= 0xD800 && u < 0xE000) {
                    u = '?';
                }
                putUtf8(text, u);
            }
        } else if (fmt == 1) {
            for (std::size_t i = 0; i < bodyLen; ++i) putUtf8(text, body[i]);
        } else {
            text.assign(reinterpret_cast<const char*>(body), bodyLen);
        }
        while (!text.empty() && (text.back() == '\0' || text.back() == ' ')) text.pop_back();
        if (text.empty() || text == lastAlias_) return;
        lastAlias_ = text;
        Event e; e.kind = Event::Alias; e.text = text;
        events_.push_back(e);
    }

    uint32_t callTimeoutMs_;
    bool     inCall_ = false;
    bool     implicit_ = false;
    uint32_t callAudio_ = 0;         // audio packets received in the call in progress
    uint32_t src_ = 0, dst_ = 0;
    uint8_t  flco_ = 0;
    uint64_t lastRx_ = 0;

    bool     haveSeq_ = false;
    uint32_t lastSeq_ = 0;
    uint32_t lost_ = 0, resyncs_ = 0, malformed_ = 0, calls_ = 0, frames_ = 0;

    uint8_t     aliasData_[28] = {0};
    uint8_t     aliasHave_ = 0;
    std::string lastAlias_;

    std::vector<Event> events_;
};

}  // namespace PiDroid
