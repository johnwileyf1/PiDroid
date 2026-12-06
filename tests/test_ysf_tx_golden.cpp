// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Golden-vector test for the YSF transmit path. Builds a fixed
//           sequence (header, 14 voice frames, terminator) from fixed AMBE
//           input and compares every byte with a stored golden file.
//           Also checks that every voice slot decodes back to its AMBE input
//           and that EncodeVD2Vch/DecodeVD2Vch round-trip.
// Usage   : test_ysf_tx_golden --generate <file>   write the golden file
//           test_ysf_tx_golden --compare  <file>   compare against it
// Spec    : YSFFrameBuilder.h frame layout (155-byte YSFD frames).
// Deviations: none. Only 49 of the 56 AMBE bits are meaningful, so the low
//           7 bits of byte 6 are always zero in test input.

#include "ysf/YsfModeFramer.h"
#include "ysf/YSFUtils.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static const size_t FRAME_LEN   = 155;
static const int    VOICE_COUNT = 14;                 // two full FN cycles (0..6)
static const size_t TOTAL_LEN   = FRAME_LEN * (VOICE_COUNT + 2);

static int g_checks = 0;
static int g_failed = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; \
    std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void makeAmbe(int frameIdx, int slot, uint8_t* a7)
{
    for (int k = 0; k < 7; k++)
        a7[k] = static_cast<uint8_t>(frameIdx * 53 + slot * 29 + k * 17
                                     + 7 * frameIdx * slot + 0x5A);
    a7[6] &= 0x80;
}

static std::vector<uint8_t> buildSequence()
{
    // Built through the ModeFramer interface, as TxSession does, so this
    // test pins what the program actually sends.
    PiDroid::YsfModeFramer yf("K5GDE");
    PiDroid::ModeFramer& b = yf;
    CHECK(b.framesPerPacket() == 5);
    CHECK(b.frameBytes() == 7);
    b.startStream();
    std::vector<uint8_t> out;

    std::vector<uint8_t> f = b.buildHeader();
    out.insert(out.end(), f.begin(), f.end());

    for (int n = 0; n < VOICE_COUNT; n++) {
        uint8_t ambe[5 * 7];
        for (int s = 0; s < 5; s++) makeAmbe(n, s, ambe + 7 * s);
        f = b.buildVoice(ambe, static_cast<uint16_t>(n));
        out.insert(out.end(), f.begin(), f.end());
    }

    f = b.buildTerminator();
    out.insert(out.end(), f.begin(), f.end());
    return out;
}

static uint64_t fnv1a(const std::vector<uint8_t>& v)
{
    uint64_t h = 1469598103934665603ULL;
    for (uint8_t c : v) { h ^= c; h *= 1099511628211ULL; }
    return h;
}

static void testStructure(const std::vector<uint8_t>& seq)
{
    std::printf("tx: structure and slot decode\n");
    CHECK(seq.size() == TOTAL_LEN);
    if (seq.size() != TOTAL_LEN) return;

    for (int i = 0; i < VOICE_COUNT + 2; i++) {
        const uint8_t* f = seq.data() + i * FRAME_LEN;
        CHECK(std::memcmp(f, "YSFD", 4) == 0);
        CHECK(std::memcmp(f + 4,  "K5GDE     ", 10) == 0);
        CHECK(std::memcmp(f + 14, "K5GDE     ", 10) == 0);
        CHECK(std::memcmp(f + 24, "ALL       ", 10) == 0);
        const bool last = (i == VOICE_COUNT + 1);
        CHECK(f[34] == static_cast<uint8_t>(((i & 0x7f) << 1) | (last ? 1 : 0)));
    }

    for (int n = 0; n < VOICE_COUNT; n++) {
        const uint8_t* f = seq.data() + (1 + n) * FRAME_LEN;
        for (int s = 0; s < 5; s++) {
            uint8_t want[7], got[7];
            makeAmbe(n, s, want);
            PiDroid::YSFUtils::DecodeVD2Vch(f + 65 + 18 * s, got);
            CHECK(std::memcmp(want, got, 7) == 0);
        }
    }
}

static void testVd2RoundTrip()
{
    std::printf("tx: EncodeVD2Vch / DecodeVD2Vch round trip\n");
    uint32_t x = 0x12345678U;
    for (int i = 0; i < 2000; i++) {
        uint8_t a[7], slot[18], back[7];
        for (int k = 0; k < 7; k++) {
            x = x * 1664525U + 1013904223U;
            a[k] = static_cast<uint8_t>(x >> 24);
        }
        a[6] &= 0x80;
        PiDroid::YSFUtils::EncodeVD2Vch(a, slot);
        PiDroid::YSFUtils::DecodeVD2Vch(slot, back);
        CHECK(std::memcmp(a, back, 7) == 0);
    }
}

static bool readFile(const char* path, std::vector<uint8_t>& out)
{
    FILE* fp = std::fopen(path, "rb");
    if (!fp) return false;
    uint8_t buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, fp)) > 0)
        out.insert(out.end(), buf, buf + n);
    std::fclose(fp);
    return true;
}

int main(int argc, char** argv)
{
    if (argc != 3 || (std::strcmp(argv[1], "--generate") != 0 &&
                      std::strcmp(argv[1], "--compare") != 0)) {
        std::printf("usage: %s --generate|--compare <golden file>\n", argv[0]);
        return 2;
    }

    const std::vector<uint8_t> seq = buildSequence();
    std::printf("sequence: %zu bytes, FNV-1a %016llx\n", seq.size(),
                static_cast<unsigned long long>(fnv1a(seq)));

    if (std::strcmp(argv[1], "--generate") == 0) {
        FILE* fp = std::fopen(argv[2], "wb");
        if (!fp) { std::printf("cannot write %s\n", argv[2]); return 2; }
        std::fwrite(seq.data(), 1, seq.size(), fp);
        std::fclose(fp);
        std::printf("golden file written: %s\n", argv[2]);
        return 0;
    }

    testStructure(seq);
    testVd2RoundTrip();

    std::printf("tx: byte-for-byte comparison with golden file\n");
    std::vector<uint8_t> golden;
    CHECK(readFile(argv[2], golden));
    CHECK(golden.size() == seq.size());
    if (golden.size() == seq.size()) {
        size_t diffs = 0, first = 0;
        for (size_t i = 0; i < seq.size(); i++)
            if (seq[i] != golden[i]) { if (!diffs) first = i; diffs++; }
        if (diffs)
            std::printf("  %zu bytes differ, first at offset %zu (frame %zu, byte %zu)\n",
                        diffs, first, first / FRAME_LEN, first % FRAME_LEN);
        CHECK(diffs == 0);
    }

    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
