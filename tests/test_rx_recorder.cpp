// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Tests the receive recorder (include/core/RxRecorder.h): the two
//           WAV files hold exactly the samples given, with correct headers,
//           the header is valid while the file is still being written, and
//           the marks file gives the right positions for fills and notes.
// Usage   : test_rx_recorder             (exit 0 = pass)

#include "core/RxRecorder.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

using namespace PiDroid;

static int g_checks = 0, g_fail = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fail; \
    std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::vector<uint8_t> slurp(const std::string& path)
{
    std::vector<uint8_t> v;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return v;
    uint8_t b[4096]; size_t n;
    while ((n = std::fread(b, 1, sizeof(b), f)) > 0) v.insert(v.end(), b, b + n);
    std::fclose(f);
    return v;
}
static uint32_t u32(const std::vector<uint8_t>& v, size_t o)
{
    return uint32_t(v[o]) | (uint32_t(v[o + 1]) << 8) | (uint32_t(v[o + 2]) << 16) | (uint32_t(v[o + 3]) << 24);
}
static uint16_t u16(const std::vector<uint8_t>& v, size_t o) { return uint16_t(v[o] | (v[o + 1] << 8)); }

// Header fields of a 16-bit mono WAV; returns the number of samples the header states, or -1.
static long wavSamples(const std::vector<uint8_t>& v, uint32_t rate)
{
    if (v.size() < 44) return -1;
    if (std::memcmp(v.data(), "RIFF", 4) || std::memcmp(v.data() + 8, "WAVEfmt ", 8) || std::memcmp(v.data() + 36, "data", 4)) return -1;
    if (u32(v, 16) != 16 || u16(v, 20) != 1 || u16(v, 22) != 1 || u32(v, 24) != rate ||
        u32(v, 28) != rate * 2 || u16(v, 32) != 2 || u16(v, 34) != 16) return -1;
    if (u32(v, 4) != 36 + u32(v, 40)) return -1;
    return long(u32(v, 40) / 2);
}

int main()
{
    char tmpl[] = "/tmp/pidroid_rec_XXXXXX";
    const char* dir = mkdtemp(tmpl);
    if (!dir) { std::printf("cannot make a temp folder\n"); return 1; }
    const std::string base = std::string(dir) + "/rx_test";

    std::printf("1: a short session\n");
    {
        RxRecorder r;
        CHECK(!r.isOpen());
        CHECK(r.open(base));
        CHECK(r.isOpen());
        int16_t a[160], b[160], z[160] = {0};
        for (int i = 0; i < 160; ++i) { a[i] = int16_t(i * 100 - 8000); b[i] = int16_t(-i * 3); }
        r.mark("stream start 3111683");
        r.chip(a, 160); r.played(a, 160, 'r');
        r.chip(b, 160); r.played(b, 160, 'r');
        r.played(z, 160, 'p');                      // a pitch fill: played only, the chip was not asked
        r.played(z, 160, 's');
        r.chip(a, 160); r.played(a, 160, 'r');
        r.mark("underrun");
        CHECK(r.playedSamples() == 800 && r.chipSamples() == 480);
        r.close();
        CHECK(!r.isOpen());

        const std::vector<uint8_t> p = slurp(base + "_played.wav"), c = slurp(base + "_chip.wav");
        CHECK(wavSamples(p, 8000) == 800 && p.size() == 44 + 1600);
        CHECK(wavSamples(c, 8000) == 480 && c.size() == 44 + 960);
        // samples are little-endian 16-bit, in the order given
        bool ok = p.size() == 44 + 1600;
        for (int i = 0; ok && i < 160; ++i) {
            ok = int16_t(u16(p, 44 + 2 * i)) == a[i] && int16_t(u16(p, 44 + 320 + 2 * i)) == b[i] &&
                 u16(p, 44 + 640 + 2 * i) == 0 && int16_t(u16(p, 44 + 1280 + 2 * i)) == a[i];
        }
        CHECK(ok);
        ok = c.size() == 44 + 960;
        for (int i = 0; ok && i < 160; ++i)
            ok = int16_t(u16(c, 44 + 2 * i)) == a[i] && int16_t(u16(c, 44 + 320 + 2 * i)) == b[i] && int16_t(u16(c, 44 + 640 + 2 * i)) == a[i];
        CHECK(ok);

        const std::vector<uint8_t> m = slurp(base + "_marks.txt");
        const std::string text(m.begin(), m.end());
        CHECK(text.find("# played_sample\tchip_sample\tevent\n") == 0);
        CHECK(text.find("0\t0\tstream start 3111683\n") != std::string::npos);
        CHECK(text.find("320\t320\tfill p 160\n") != std::string::npos);
        CHECK(text.find("480\t320\tfill s 160\n") != std::string::npos);
        CHECK(text.find("800\t480\tunderrun\n") != std::string::npos);
        CHECK(text.find("fill r") == std::string::npos);     // real speech gets no line
    }

    std::printf("2: the header is valid while the file is still open\n");
    {
        WavFile w;
        const std::string path = std::string(dir) + "/live.wav";
        CHECK(w.open(path));
        int16_t x[160];
        for (int i = 0; i < 160; ++i) x[i] = int16_t(i);
        for (int k = 0; k < 120; ++k) w.write(x, 160);        // 19200 samples = 2.4 s
        const std::vector<uint8_t> v = slurp(path);            // read behind the writer's back
        const long n = wavSamples(v, 8000);
        CHECK(n >= 16000 && n <= 19200);                       // refreshed at least every second of audio
        CHECK(long(v.size()) >= 44 + n * 2);
        w.write(nullptr, 160);                                 // ignored
        w.write(x, 0);
        CHECK(w.samples() == 19200);
        w.close();
        CHECK(wavSamples(slurp(path), 8000) == 19200);
        w.close();                                             // twice is harmless
    }

    std::printf("3: a folder that does not exist\n");
    {
        RxRecorder r;
        CHECK(!r.open(std::string(dir) + "/missing/rx"));
        CHECK(!r.isOpen());
        int16_t x[160] = {0};
        r.chip(x, 160); r.played(x, 160, 'p'); r.mark("nothing");   // all ignored, no crash
        CHECK(r.playedSamples() == 0);
    }

    const std::string cmd = std::string("rm -rf '") + dir + "'";
    if (std::system(cmd.c_str()) != 0) std::printf("  (temp folder %s not removed)\n", dir);
    std::printf("test_rx_recorder: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
