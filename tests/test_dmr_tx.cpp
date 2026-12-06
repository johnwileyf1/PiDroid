// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Tests DmrModeFramer (what DMR transmit puts on the wire) with no
//           Qt and no network: the 12-byte link-control record for a group and
//           a private call, the header, voice and terminator frames, the TX
//           frame wrapper shared with DmrNetwork, and the Rewind packet the
//           network builds from each (type, real-time flag, sequence, length).
// Usage   : test_dmr_tx   (exit status 0 = pass)

#include "dmr/DmrModeFramer.h"
#include "dmr/RewindPacket.h"

#include <cstdint>
#include <cstdio>
#include <vector>

using namespace PiDroid;

static int g_checks = 0, g_failed = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_failed; \
    std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

typedef std::vector<uint8_t> Bytes;

static Bytes payloadOf(const Bytes& frame)
{
    uint16_t t; const uint8_t* p; std::size_t n;
    if (!DmrTx::splitFrame(frame.data(), frame.size(), t, p, n)) return Bytes();
    return Bytes(p, p + n);
}
static uint16_t typeOf(const Bytes& frame)
{
    uint16_t t = 0xFFFF; const uint8_t* p; std::size_t n;
    DmrTx::splitFrame(frame.data(), frame.size(), t, p, n);
    return t;
}

int main()
{
    // Group call: DMR ID 3111683 (0x2F7B03) to TG 91 (0x00005B).
    {
        DmrModeFramer f(3111683, 91);
        CHECK(f.framesPerPacket() == 3 && f.frameBytes() == 9);
        const Bytes h = f.buildHeader();
        CHECK(typeOf(h) == Rewind::kVoiceHeader && typeOf(h) == 0x0911);
        const Bytes lc = payloadOf(h);
        const Bytes want = {0x00, 0x00, 0x00, 0x00, 0x00, 0x5B, 0x2F, 0x7B, 0x03, 0x00, 0x00, 0x00};
        CHECK(lc == want);
        CHECK(f.lcRecord() == want);
        CHECK(!f.isPrivate());
    }
    // Private call to the Parrot (9990 = 0x002706): FLCO 3.
    {
        CHECK(DmrModeFramer::isPrivateTarget(9990));
        CHECK(!DmrModeFramer::isPrivateTarget(91) && !DmrModeFramer::isPrivateTarget(0)
              && !DmrModeFramer::isPrivateTarget(9));
        DmrModeFramer f(3111683, 9990, true);
        const Bytes lc = payloadOf(f.buildHeader());
        const Bytes want = {0x03, 0x00, 0x00, 0x00, 0x27, 0x06, 0x2F, 0x7B, 0x03, 0x00, 0x00, 0x00};
        CHECK(lc == want);
        CHECK(f.isPrivate() && f.destination() == 9990 && f.source() == 3111683);
    }
    // Largest IDs (24 bits) keep all three bytes.
    {
        DmrModeFramer f(0xFFFFFF, 0xABCDEF);
        const Bytes lc = payloadOf(f.buildHeader());
        CHECK(lc[3] == 0xAB && lc[4] == 0xCD && lc[5] == 0xEF && lc[6] == 0xFF && lc[7] == 0xFF && lc[8] == 0xFF);
    }
    // Voice: three 9-byte frames, passed through unchanged, type 0x0920.
    {
        DmrModeFramer f(3111683, 91);
        uint8_t fr[27];
        for (int i = 0; i < 27; ++i) fr[i] = uint8_t(i * 3 + 1);
        const Bytes v = f.buildVoice(fr, 7);
        CHECK(typeOf(v) == Rewind::kAudioFrame && typeOf(v) == 0x0920);
        const Bytes pl = payloadOf(v);
        CHECK(pl.size() == 27);
        bool same = pl.size() == 27;
        for (int i = 0; same && i < 27; ++i) same = pl[i] == fr[i];
        CHECK(same);
        CHECK(f.buildVoice(fr, 0) == v);               // the counter does not matter
    }
    // Terminator: empty by default (the example client), the LC record on request.
    {
        DmrModeFramer a(3111683, 91);
        const Bytes t = a.buildTerminator();
        CHECK(typeOf(t) == Rewind::kVoiceTerminator && typeOf(t) == 0x0912);
        CHECK(payloadOf(t).empty() && t.size() == 2);
        DmrModeFramer b(3111683, 91, false, true);
        CHECK(payloadOf(b.buildTerminator()) == b.lcRecord());
    }
    // The wrapper rejects a frame without its type; empty payload is fine.
    {
        uint16_t t; const uint8_t* p; std::size_t n;
        const uint8_t one[1] = {0x11};
        CHECK(!DmrTx::splitFrame(one, 1, t, p, n));
        CHECK(!DmrTx::splitFrame(nullptr, 5, t, p, n));
        const uint8_t two[2] = {0x12, 0x09};
        CHECK(DmrTx::splitFrame(two, 2, t, p, n) && t == 0x0912 && n == 0);
    }
    // The Rewind packet DmrNetwork builds from a frame: 18-byte header + payload,
    // real-time flag, the counter, little-endian length.
    {
        DmrModeFramer f(3111683, 91);
        const Bytes fr = f.buildHeader();
        uint16_t t; const uint8_t* p; std::size_t n;
        DmrTx::splitFrame(fr.data(), fr.size(), t, p, n);
        const Bytes pkt = Rewind::build(t, Rewind::kFlagRealTime, 2, p, n);
        CHECK(pkt.size() == 18 + 12);
        Rewind::Header h; const uint8_t* pp = nullptr;
        CHECK(Rewind::parse(pkt.data(), pkt.size(), h, pp));
        CHECK(h.type == 0x0911 && h.flags == 1 && h.sequence == 2 && h.length == 12);
        CHECK(pkt[8] == 0x11 && pkt[9] == 0x09 && pkt[10] == 0x01 && pkt[11] == 0x00 && pkt[16] == 12);
    }

    std::printf("test_dmr_tx: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
