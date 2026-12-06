// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Pins the Rewind packet builder/parser (include/dmr/RewindPacket.h)
//           to bytes seen on the wire. The KEEP_ALIVE and CHALLENGE hex
//           strings are the live capture of 2026-11-29 12:05 (terminal
//           protocol notes, section 10). The expected bytes below are typed
//           independently of the code under test.
// Usage   : test_rewind_packet        (exit status 0 = pass)

#include "dmr/RewindPacket.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace PiDroid::Rewind;

static int g_checks = 0, g_fail = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fail; \
    std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::vector<uint8_t> hex(const char* s)
{
    std::vector<uint8_t> v;
    for (; s[0] && s[1]; s += 2) {
        char b[3] = {s[0], s[1], 0};
        v.push_back(uint8_t(std::strtoul(b, nullptr, 16)));
    }
    return v;
}

int main()
{
    // 1. KEEP_ALIVE exactly as sent in the 12:05 probe (38 bytes).
    const auto ka = hex("524557494e44303100000000000000001400"
                        "037b2f0021506944726f696420322e302d646576");
    CHECK(ka.size() == 38);
    CHECK(buildKeepAlive(0, 3111683, "PiDroid 2.0-dev") == ka);

    // Sequence number is little-endian at offset 12.
    const auto ka2 = buildKeepAlive(0x01020304u, 3111683, "PiDroid 2.0-dev");
    CHECK(ka2[12] == 0x04 && ka2[13] == 0x03 && ka2[14] == 0x02 && ka2[15] == 0x01);

    // 2. Parse the server's CHALLENGE reply from the same capture (22 bytes).
    const auto ch = hex("524557494e44303102000000000000000400c56ebe98");
    Header h; const uint8_t* pl = nullptr;
    CHECK(ch.size() == 22);
    CHECK(parse(ch.data(), ch.size(), h, pl));
    CHECK(h.type == kChallenge && h.flags == 0 && h.sequence == 0 && h.length == 4);
    CHECK(pl == ch.data() + 18);
    CHECK(pl[0] == 0xc5 && pl[1] == 0x6e && pl[2] == 0xbe && pl[3] == 0x98);

    // 3. Parse our own KEEP_ALIVE back.
    CHECK(parse(ka.data(), ka.size(), h, pl));
    CHECK(h.type == kKeepAlive && h.length == 20);

    // 4. Server KEEP_ALIVE with no payload (18 bytes), server sequence 2.
    const auto sk = hex("524557494e44303100000000020000000000");
    CHECK(sk.size() == 18);
    CHECK(parse(sk.data(), sk.size(), h, pl));
    CHECK(h.type == kKeepAlive && h.sequence == 2 && h.length == 0);

    // 5. Rejections.
    auto bad = ch; bad[0] = 'X';
    CHECK(!parse(bad.data(), bad.size(), h, pl));              // wrong signature
    CHECK(!parse(ch.data(), 17, h, pl));                       // shorter than header
    CHECK(!parse(ch.data(), 21, h, pl));                       // length field overruns data
    CHECK(!parse(nullptr, 30, h, pl));
    auto big = ch; big[16] = 0xFF; big[17] = 0xFF;
    CHECK(!parse(big.data(), big.size(), h, pl));              // absurd length
    auto extra = ch; extra.push_back(0x55);                    // trailing byte is tolerated
    CHECK(parse(extra.data(), extra.size(), h, pl) && h.length == 4);
    // a failed parse leaves the caller's header untouched
    Header keep; keep.type = 0x1234;
    CHECK(!parse(bad.data(), bad.size(), keep, pl) && keep.type == 0x1234);

    // 6. AUTHENTICATION: header + the 32 digest bytes, unchanged.
    uint8_t dg[32];
    for (int i = 0; i < 32; ++i) dg[i] = uint8_t(0xA0 + i);
    const auto au = buildAuthentication(1, dg);
    CHECK(au.size() == 50);
    CHECK(std::vector<uint8_t>(au.begin(), au.begin() + 18) ==
          hex("524557494e44303103000000010000002000"));
    CHECK(std::memcmp(au.data() + 18, dg, 32) == 0);

    // 7. SUBSCRIPTION group voice (7) to TG 91: 07000000 5b000000.
    const auto su = buildSubscription(3, kSubscribeGroupVoice, 91);
    CHECK(su == hex("524557494e44303101090000030000000800" "070000005b000000"));

    // 8. CLOSE: header only, type 1.
    CHECK(buildClose(5) == hex("524557494e44303101000000050000000000"));

    // 9. Round trip for every builder.
    for (const auto& pkt : {ka, au, su, buildClose(9)}) {
        CHECK(parse(pkt.data(), pkt.size(), h, pl));
        CHECK(size_t(h.length) + 18 == pkt.size());
    }

    std::printf("test_rewind_packet: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
