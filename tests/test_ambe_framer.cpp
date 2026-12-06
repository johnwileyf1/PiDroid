// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Tests AMBEFramer against the reply layouts of the AMBE-3000
//           reference Rev 6 (total bytes = LENGTH + 4): a DMR encode reply
//           must keep all 9 AMBE bytes, a YSF encode reply, a PCM reply, the short
//           configuration replies, byte-at-a-time feeding, back-to-back
//           frames and leading noise.
// Usage   : test_ambe_framer   (exit status 0 = pass)

#include "vocoder/AMBEFramer.h"

#include <cstdint>
#include <cstdio>
#include <vector>

using namespace PiDroid;

static int g_checks = 0, g_failed = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_failed; \
    std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

typedef std::vector<uint8_t> Bytes;

static Bytes reply(uint8_t type, const Bytes& rest)   // rest = opcode + data
{
    Bytes b{0x61, uint8_t(rest.size() >> 8), uint8_t(rest.size() & 0xFF), type};
    b.insert(b.end(), rest.begin(), rest.end());
    return b;
}

int main()
{
    // DMR encode reply: 61 00 0B 01 01 48 + 9 bytes (15 bytes total).
    Bytes dmrData{0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99};
    Bytes rest{0x01, 0x48};
    rest.insert(rest.end(), dmrData.begin(), dmrData.end());
    Bytes dmr = reply(0x01, rest);
    CHECK(dmr.size() == 15 && dmr[2] == 0x0B);
    {
        AMBEFramer f; AMBEFrame o;
        f.feed(dmr.data(), dmr.size());
        CHECK(f.popFrame(o));
        CHECK(o.payload.size() == 12);
        CHECK(o.payload[0] == 0x01 && o.payload[1] == 0x01 && o.payload[2] == 0x48);
        CHECK(Bytes(o.payload.begin() + 3, o.payload.end()) == dmrData);   // all 9 bytes
        CHECK(!f.popFrame(o));
    }

    // YSF encode reply: 61 00 09 01 01 31 + 6 data + 1 flag byte (13 total).
    Bytes ysf{0x61,0x00,0x09,0x01,0x01,0x31,0xCD,0x4A,0xC3,0x01,0xB6,0xE6,0x00};
    {
        AMBEFramer f; AMBEFrame o;
        f.feed(ysf.data(), ysf.size());
        CHECK(f.popFrame(o));
        CHECK(o.payload.size() == 10);
        CHECK(o.payload[0] == 0x01 && o.payload[1] == 0x01 && o.payload[2] == 0x31);
        CHECK(o.payload[3] == 0xCD && o.payload[8] == 0xE6);
    }

    // PCM reply: 61 01 42 02 00 A0 + 320 bytes (326 total); last byte kept.
    Bytes prest{0x00, 0xA0};
    for (int i = 0; i < 320; ++i) prest.push_back(uint8_t(i));
    Bytes pcm = reply(0x02, prest);
    CHECK(pcm.size() == 326 && pcm[1] == 0x01 && pcm[2] == 0x42);
    {
        AMBEFramer f; AMBEFrame o;
        f.feed(pcm.data(), pcm.size());
        CHECK(f.popFrame(o));
        CHECK(o.payload.size() == 323);
        CHECK(o.payload.back() == uint8_t(319));
    }

    // Configuration replies: gain/ratep 61 00 02 00 4B 00 (6), reset 61 00 01 00 39 (5).
    Bytes gain{0x61,0x00,0x02,0x00,0x4B,0x00};
    Bytes rst {0x61,0x00,0x01,0x00,0x39};
    {
        AMBEFramer f; AMBEFrame o;
        f.feed(rst.data(), rst.size());
        CHECK(f.popFrame(o) && o.payload.size() == 2 && o.payload[0] == 0x00);
        f.feed(gain.data(), gain.size());
        CHECK(f.popFrame(o) && o.payload.size() == 3 && o.payload[1] == 0x4B);
    }

    // One byte at a time, and two frames back to back with leading noise.
    {
        AMBEFramer f; AMBEFrame o;
        for (uint8_t b : dmr) {
            CHECK(!f.popFrame(o));
            f.feed(&b, 1);
        }
        CHECK(f.popFrame(o) && o.payload.size() == 12);

        Bytes two{0x00, 0x13};                       // noise before the start byte
        two.insert(two.end(), dmr.begin(), dmr.end());
        two.insert(two.end(), gain.begin(), gain.end());
        two.insert(two.end(), dmr.begin(), dmr.end());
        f.feed(two.data(), two.size());
        CHECK(f.popFrame(o) && o.payload.size() == 12);
        CHECK(f.popFrame(o) && o.payload.size() == 3);
        CHECK(f.popFrame(o) && o.payload.size() == 12);
        CHECK(!f.popFrame(o));
    }

    std::printf("test_ambe_framer: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
