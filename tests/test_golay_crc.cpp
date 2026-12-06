// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Unit tests for the shared FEC primitives used by every YSF frame:
//           CGolay24128 (Golay 24,12) and CCRC (CCITT-16 variants).
// Spec    : Round-trip and error-correction behaviour only. No external
//           vectors yet; golden-capture comparisons are in test_ysf_tx_golden.
// Deviations: none.

#include "Golay24128.h"
#include "CRCenc.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

static int g_checks = 0;
static int g_failed = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; \
    std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void testGolayRoundTrip()
{
    std::printf("golay: round trip, all 4096 data words\n");
    for (uint32_t d = 0; d < 4096U; d++) {
        uint32_t code = CGolay24128::encode24128(d);
        CHECK((code >> 12) == d || (code & 0xFFFU) == d);   // data in one half
        CHECK(CGolay24128::decode24128(code) == d);
    }
}

static void testGolaySingleBitErrors()
{
    std::printf("golay: every single-bit error corrected\n");
    for (uint32_t d = 0; d < 4096U; d += 7) {
        uint32_t code = CGolay24128::encode24128(d);
        for (int b = 0; b < 24; b++)
            CHECK(CGolay24128::decode24128(code ^ (1U << b)) == d);
    }
}

static void testGolayThreeBitErrors()
{
    std::printf("golay: sample of 3-bit errors corrected\n");
    for (uint32_t d = 0; d < 4096U; d += 97) {
        uint32_t code = CGolay24128::encode24128(d);
        for (int a = 0; a < 24; a += 5)
            for (int b = a + 1; b < 24; b += 7)
                for (int c = b + 1; c < 24; c += 3)
                    CHECK(CGolay24128::decode24128(code ^ (1U << a) ^ (1U << b) ^ (1U << c)) == d);
    }
}

static void testCrc()
{
    std::printf("crc: CCITT add/check, flip detection\n");
    uint8_t buf[12];
    for (int i = 0; i < 10; i++) buf[i] = (uint8_t)(i * 31 + 5);
    buf[10] = buf[11] = 0;

    uint8_t a[12]; std::memcpy(a, buf, sizeof a);
    CCRC::addCCITT161(a, 12);
    CHECK(CCRC::checkCCITT161(a, 12));
    for (int byte = 0; byte < 12; byte++)
        for (int bit = 0; bit < 8; bit++) {
            uint8_t t[12]; std::memcpy(t, a, sizeof t);
            t[byte] ^= (uint8_t)(1U << bit);
            CHECK(!CCRC::checkCCITT161(t, 12));
        }

    uint8_t b[12]; std::memcpy(b, buf, sizeof b);
    CCRC::addCCITT162(b, 12);
    CHECK(CCRC::checkCCITT162(b, 12));
    uint8_t u[12]; std::memcpy(u, b, sizeof u); u[3] ^= 0x10;
    CHECK(!CCRC::checkCCITT162(u, 12));
}

int main()
{
    testGolayRoundTrip();
    testGolaySingleBitErrors();
    testGolayThreeBitErrors();
    testCrc();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
