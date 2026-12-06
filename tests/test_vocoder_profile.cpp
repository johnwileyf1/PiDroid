// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Pins the YSF vocoder profile to the exact bytes sent to the
//           DVStick30 (reset, gain, rate, decode request). It pins the DMR
//           profile to the bytes proven on the stick, and checks the length rule that every
//           profile must obey (total bytes = LENGTH field + 4).
// Usage   : test_vocoder_profile        (exit status 0 = pass)
// Spec    : AMBE3000_Protocol_Reference_Rev6.md (packet = 61 LEN_HI LEN_LO
//           TYPE ...; total = LENGTH + 4).
// Deviations: none.
//
// The expected bytes below are typed out here on purpose, copied from the
// YSF path and AMBE3000_Protocol_Reference_Rev6.md (DMR).
// They must not be derived from the profile.

#include "vocoder/VocoderProfile.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

static int g_checks = 0;
static int g_failed = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; \
    std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

// YSF values, typed independently of VocoderProfile.h.
static const uint8_t YSF_RESET[6]  = { 0x61, 0x00, 0x02, 0x00, 0x33, 0x31 };
static const uint8_t YSF_GAIN[7]   = { 0x61, 0x00, 0x03, 0x00, 0x4B, 0xEF, 0x1E };
static const uint8_t YSF_RATEP[17] = { 0x61, 0x00, 0x0D, 0x00, 0x0A,
                                       0x04, 0x31, 0x07, 0x54,
                                       0x00, 0x00, 0x00, 0x00,
                                       0x00, 0x00, 0x70, 0x31 };
// YSF decodeAsync(): 13-byte request, 6-byte header then 7 AMBE bytes.
static const uint8_t YSF_DECODE_HDR[6] = { 0x61, 0x00, 0x09, 0x01, 0x01, 0x31 };

// DMR values proven on the DVStick30, typed independently.
static const uint8_t DMR_RESET[6]  = { 0x61, 0x00, 0x02, 0x00, 0x33, 0x31 };
static const uint8_t DMR_GAIN[7]   = { 0x61, 0x00, 0x03, 0x00, 0x4B, 0x00, 0x00 };
static const uint8_t DMR_RATEP[17] = { 0x61, 0x00, 0x0D, 0x00, 0x0A,
                                       0x04, 0x31, 0x07, 0x54,
                                       0x24, 0x00, 0x00, 0x00,
                                       0x00, 0x00, 0x6F, 0x48 };
static const uint8_t DMR_DECODE_HDR[6] = { 0x61, 0x00, 0x0B, 0x01, 0x01, 0x48 };

// Same assembly as AMBEEngine::decodeAsync(), kept here so the test does not
// need the serial-port code.
static std::vector<uint8_t> buildDecodeRequest(const PiDroid::VocoderProfile& p,
                                               const uint8_t* ambe)
{
    std::vector<uint8_t> out(p.decodeHeader, p.decodeHeader + p.decodeHeaderLen);
    out.insert(out.end(), ambe, ambe + p.decodeAmbeBytes);
    return out;
}

// LENGTH-field rule for any DVSI packet: total bytes = LENGTH + 4.
static bool lengthRuleHolds(const uint8_t* pkt, std::size_t total)
{
    if (total < 4 || pkt[0] != 0x61) return false;
    const std::size_t len = (std::size_t(pkt[1]) << 8) | pkt[2];
    return total == len + 4;
}

static void testYsfBytes()
{
    const PiDroid::VocoderProfile& p = PiDroid::ysfProfile();

    CHECK(std::strcmp(p.name, "YSF") == 0);

    CHECK(p.resetLen == sizeof(YSF_RESET));
    CHECK(std::memcmp(p.reset, YSF_RESET, sizeof(YSF_RESET)) == 0);

    CHECK(p.gainLen == sizeof(YSF_GAIN));
    CHECK(std::memcmp(p.gain, YSF_GAIN, sizeof(YSF_GAIN)) == 0);

    CHECK(p.ratepLen == sizeof(YSF_RATEP));
    CHECK(std::memcmp(p.ratep, YSF_RATEP, sizeof(YSF_RATEP)) == 0);

    CHECK(p.decodeHeaderLen == sizeof(YSF_DECODE_HDR));
    CHECK(std::memcmp(p.decodeHeader, YSF_DECODE_HDR, sizeof(YSF_DECODE_HDR)) == 0);

    CHECK(p.decodeAmbeBytes == 7);
    CHECK(p.encodeChipBytes == 6);
    CHECK(p.encodeFrameBytes == 7);
}

static void testYsfDecodeRequest()
{
    const PiDroid::VocoderProfile& p = PiDroid::ysfProfile();

    const uint8_t ambe[7] = { 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6, 0x80 };
    std::vector<uint8_t> req = buildDecodeRequest(p, ambe);

    // What the YSF path builds: 13 bytes, the fixed header then the AMBE bytes.
    uint8_t want[13];
    std::memcpy(want, YSF_DECODE_HDR, 6);
    std::memcpy(want + 6, ambe, 7);

    CHECK(req.size() == sizeof(want));
    CHECK(req.size() == sizeof(want) &&
          std::memcmp(req.data(), want, sizeof(want)) == 0);
}

static void testDmrBytes()
{
    const PiDroid::VocoderProfile& p = PiDroid::dmrProfile();

    CHECK(std::strcmp(p.name, "DMR") == 0);

    CHECK(p.resetLen == sizeof(DMR_RESET));
    CHECK(std::memcmp(p.reset, DMR_RESET, sizeof(DMR_RESET)) == 0);

    CHECK(p.gainLen == sizeof(DMR_GAIN));
    CHECK(std::memcmp(p.gain, DMR_GAIN, sizeof(DMR_GAIN)) == 0);

    CHECK(p.ratepLen == sizeof(DMR_RATEP));
    CHECK(std::memcmp(p.ratep, DMR_RATEP, sizeof(DMR_RATEP)) == 0);

    CHECK(p.decodeHeaderLen == sizeof(DMR_DECODE_HDR));
    CHECK(std::memcmp(p.decodeHeader, DMR_DECODE_HDR, sizeof(DMR_DECODE_HDR)) == 0);

    CHECK(p.decodeAmbeBytes == 9);
    CHECK(p.encodeChipBytes == 9);
    CHECK(p.encodeFrameBytes == 9);

    // The two modes differ where they must: gain, rate words, decode header.
    const PiDroid::VocoderProfile& y = PiDroid::ysfProfile();
    CHECK(std::memcmp(p.reset, y.reset, y.resetLen) == 0);   // reset is shared
    CHECK(std::memcmp(p.gain, y.gain, y.gainLen) != 0);
    CHECK(std::memcmp(p.ratep, y.ratep, y.ratepLen) != 0);
}

static void testDmrDecodeRequest()
{
    const PiDroid::VocoderProfile& p = PiDroid::dmrProfile();

    // Nine AMBE bytes exactly as the network sends them: no reordering.
    const uint8_t ambe[9] = { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09 };
    std::vector<uint8_t> req = buildDecodeRequest(p, ambe);

    uint8_t want[15];
    std::memcpy(want, DMR_DECODE_HDR, 6);
    std::memcpy(want + 6, ambe, 9);

    CHECK(req.size() == sizeof(want));
    CHECK(req.size() == sizeof(want) &&
          std::memcmp(req.data(), want, sizeof(want)) == 0);
}

static void testLengthRule(const PiDroid::VocoderProfile& p)
{
    CHECK(lengthRuleHolds(p.reset, p.resetLen));
    CHECK(lengthRuleHolds(p.gain,  p.gainLen));
    CHECK(lengthRuleHolds(p.ratep, p.ratepLen));

    uint8_t ambe[16] = {0};
    std::vector<uint8_t> req = buildDecodeRequest(p, ambe);
    CHECK(lengthRuleHolds(req.data(), req.size()));

    // Frame sizes must be consistent with each other.
    CHECK(p.encodeFrameBytes >= p.encodeChipBytes);
    CHECK(p.decodeAmbeBytes > 0 && p.decodeAmbeBytes <= 16);
}

int main()
{
    testYsfBytes();
    testYsfDecodeRequest();
    testDmrBytes();
    testDmrDecodeRequest();
    testLengthRule(PiDroid::ysfProfile());
    testLengthRule(PiDroid::dmrProfile());

    std::printf("test_vocoder_profile: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
