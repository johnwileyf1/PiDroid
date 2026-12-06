// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Tests the DMR receive decoder (include/dmr/DmrRxDecoder.h) two
//           ways. (1) Replay of two golden files built from real BrandMeister
//           captures of 2026-11-29 (structure real, IDs/alias/audio synthetic;
//           built from real captures): call boundaries, every
//           AMBE frame bit for bit, the real lost packet, calls that never
//           terminate, talker aliases. (2) Hand-built packets for the edge
//           cases: repeated headers, audio without a header, a new caller
//           interrupting, call time-out, sequence gaps, restarts and wrap,
//           malformed packets, alias formats.
// Usage   : test_dmr_rx_decoder <golden_1.bin> <golden_2.bin>   (exit 0 = pass)
// Expected counts below come from an independent Python pass over the golden
// files (not from the decoder) and from the capture analysis in the protocol
// notes, section 12 and 13.

#include "dmr/DmrRxDecoder.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace PiDroid;
using Ev = DmrRxDecoder::Event;
using Bytes = std::vector<uint8_t>;

static int g_checks = 0, g_fail = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fail; \
    std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

struct Rec { uint32_t t; Bytes dg; };

static bool readGolden(const char* path, std::vector<Rec>& out)
{
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    for (;;) {
        uint8_t h[6];
        if (std::fread(h, 1, 6, f) != 6) break;
        const uint32_t t = h[0] | (h[1] << 8) | (h[2] << 16) | (uint32_t(h[3]) << 24);
        const unsigned len = h[4] | (h[5] << 8);
        Rec r; r.t = t; r.dg.resize(len);
        if (std::fread(r.dg.data(), 1, len, f) != len) { std::fclose(f); return false; }
        out.push_back(r);
    }
    std::fclose(f);
    return true;
}

// Replays a golden file, returns every event in order.
static std::vector<Ev> replay(const std::vector<Rec>& recs, DmrRxDecoder& d, bool finalTick = true)
{
    std::vector<Ev> all;
    uint64_t last = 0;
    for (const Rec& r : recs) {
        d.tick(r.t);
        Rewind::Header h; const uint8_t* pl = nullptr;
        if (Rewind::parse(r.dg.data(), r.dg.size(), h, pl)) d.feed(h, pl, r.t);
        for (const Ev& e : d.takeEvents()) all.push_back(e);
        last = r.t;
    }
    if (finalTick) {
        d.tick(last + 3000);
        for (const Ev& e : d.takeEvents()) all.push_back(e);
    }
    return all;
}

static int countKind(const std::vector<Ev>& v, Ev::Kind k)
{
    int n = 0;
    for (const Ev& e : v) if (e.kind == k) ++n;
    return n;
}

// ---- hand-built packets ---------------------------------------------------
static Bytes lcPayload(uint8_t flco, uint32_t dst, uint32_t src)
{
    Bytes p(12, 0);
    p[0] = flco;
    p[3] = uint8_t(dst >> 16); p[4] = uint8_t(dst >> 8); p[5] = uint8_t(dst);
    p[6] = uint8_t(src >> 16); p[7] = uint8_t(src >> 8); p[8] = uint8_t(src);
    return p;
}

static Bytes audioPayload(uint8_t seed)
{
    Bytes p(27);
    for (int i = 0; i < 27; ++i) p[i] = uint8_t(seed + i);
    return p;
}

// Feed one packet through the decoder and return the events it produced.
static std::vector<Ev> push(DmrRxDecoder& d, uint16_t type, uint16_t flags, uint32_t seq,
                            const Bytes& pl, uint64_t t)
{
    Rewind::Header h; h.type = type; h.flags = flags; h.sequence = seq; h.length = uint16_t(pl.size());
    d.feed(h, pl.data(), t);
    return d.takeEvents();
}

static std::vector<Ev> hdr(DmrRxDecoder& d, uint32_t seq, uint32_t src, uint64_t t, uint32_t dst = 91, uint8_t flco = 0)
{ return push(d, Rewind::kVoiceHeader, Rewind::kFlagRealTime, seq, lcPayload(flco, dst, src), t); }
static std::vector<Ev> aud(DmrRxDecoder& d, uint32_t seq, uint8_t seed, uint64_t t)
{ return push(d, Rewind::kAudioFrame, Rewind::kFlagRealTime, seq, audioPayload(seed), t); }
static std::vector<Ev> term(DmrRxDecoder& d, uint32_t seq, uint32_t src, uint64_t t)
{ return push(d, Rewind::kVoiceTerminator, Rewind::kFlagRealTime, seq, lcPayload(0, 91, src), t); }
static std::vector<Ev> emb(DmrRxDecoder& d, uint8_t blk, const Bytes& seven, uint64_t t)
{
    Bytes p; p.push_back(blk); p.push_back(0); p.insert(p.end(), seven.begin(), seven.end());
    return push(d, Rewind::kEmbeddedData, 0, 100 + blk, p, t);
}

// Alias bytes: [fmt|len] + body, split into 7-byte blocks.
static std::vector<Bytes> aliasBlocks(unsigned fmt, unsigned len, const Bytes& body)
{
    Bytes data; data.push_back(uint8_t((fmt << 6) | (len << 1)));
    data.insert(data.end(), body.begin(), body.end());
    data.resize(28, 0);
    std::vector<Bytes> b;
    for (int i = 0; i < 4; ++i) b.push_back(Bytes(data.begin() + 7 * i, data.begin() + 7 * i + 7));
    return b;
}

int main(int argc, char** argv)
{
    if (argc < 3) { std::printf("usage: test_dmr_rx_decoder golden1 golden2\n"); return 2; }

    // =================== 1. Golden file 1: three calls, aliases, no loss =====
    {
        std::vector<Rec> recs;
        CHECK(readGolden(argv[1], recs));
        CHECK(recs.size() == 882);
        DmrRxDecoder d;
        const std::vector<Ev> ev = replay(recs, d);

        CHECK(countKind(ev, Ev::CallStart) == 3);
        CHECK(countKind(ev, Ev::CallEnd) == 3);
        CHECK(countKind(ev, Ev::Frame) == 781 * 3);
        CHECK(countKind(ev, Ev::Gap) == 0);
        CHECK(countKind(ev, Ev::Alias) == 3);
        CHECK(d.lostPackets() == 0 && d.malformed() == 0 && d.resyncs() == 0);

        // call list in order
        std::vector<Ev> starts, ends;
        for (const Ev& e : ev) { if (e.kind == Ev::CallStart) starts.push_back(e);
                                 if (e.kind == Ev::CallEnd) ends.push_back(e); }
        if (starts.size() == 3 && ends.size() == 3) {
            for (int i = 0; i < 3; ++i) {
                CHECK(starts[i].src == 9100001u + i && starts[i].dst == 91 && starts[i].flco == 0);
                CHECK(!starts[i].implicit);
                CHECK(ends[i].src == 9100001u + i);
            }
            CHECK(!ends[0].timedOut && !ends[1].timedOut);   // calls 1 and 2 had a terminator
            CHECK(ends[2].timedOut);                         // call 3 was cut off by the end of the capture
        }

        // frames per call: 12, 125, 644 audio packets
        {
            int call = -1; int perCall[3] = {0, 0, 0};
            for (const Ev& e : ev) {
                if (e.kind == Ev::CallStart) ++call;
                else if (e.kind == Ev::Frame && call >= 0 && call < 3) ++perCall[call];
            }
            CHECK(perCall[0] == 12 * 3 && perCall[1] == 125 * 3 && perCall[2] == 644 * 3);
        }

        // every frame bit for bit against the golden file's own audio payloads
        {
            Bytes expect;
            for (const Rec& r : recs) {
                Rewind::Header h; const uint8_t* pl = nullptr;
                if (Rewind::parse(r.dg.data(), r.dg.size(), h, pl) && h.type == Rewind::kAudioFrame)
                    expect.insert(expect.end(), pl, pl + 27);
            }
            Bytes got;
            for (const Ev& e : ev) if (e.kind == Ev::Frame) got.insert(got.end(), e.frame, e.frame + 9);
            CHECK(expect.size() == 781 * 27);
            CHECK(got == expect);
        }

        // aliases: two before their call starts, one in the middle of a call
        {
            std::vector<std::string> texts; std::vector<size_t> aliasAt, startAt;
            for (size_t i = 0; i < ev.size(); ++i) {
                if (ev[i].kind == Ev::Alias) { texts.push_back(ev[i].text); aliasAt.push_back(i); }
                if (ev[i].kind == Ev::CallStart) startAt.push_back(i);
            }
            if (texts.size() == 3 && startAt.size() == 3) {
                CHECK(texts[0] == "ALIAS TEST #1" && texts[1] == "ALIAS TEST #2" && texts[2] == "TEST ALIAS 3");
                // calls 1 and 2: alias arrives just before the header; call 3: during the call
                CHECK(aliasAt[0] < startAt[0] && aliasAt[1] < startAt[1]);
                CHECK(aliasAt[2] > startAt[2]);
            }
        }
    }

    // =================== 2. Golden file 2: five calls, one lost packet ======
    {
        std::vector<Rec> recs;
        CHECK(readGolden(argv[2], recs));
        CHECK(recs.size() == 276);
        DmrRxDecoder d;
        const std::vector<Ev> ev = replay(recs, d);

        CHECK(countKind(ev, Ev::CallStart) == 5);
        CHECK(countKind(ev, Ev::CallEnd) == 5);
        CHECK(countKind(ev, Ev::Frame) == 248 * 3);
        CHECK(countKind(ev, Ev::Alias) == 0);
        CHECK(countKind(ev, Ev::Gap) == 1);
        CHECK(d.lostPackets() == 1);

        // the lost packet sits inside call 1, after its audio and before its end
        int call = 0; bool inCall1 = false, gapInCall1 = false; int framesBeforeGap = -1, framesSoFar = 0;
        for (const Ev& e : ev) {
            if (e.kind == Ev::CallStart) { ++call; inCall1 = (call == 1); }
            if (e.kind == Ev::Frame && call == 1) ++framesSoFar;
            if (e.kind == Ev::Gap && inCall1) { gapInCall1 = true; framesBeforeGap = framesSoFar; CHECK(e.lost == 1); }
            if (e.kind == Ev::CallEnd && call == 1) inCall1 = false;
        }
        CHECK(gapInCall1 && framesBeforeGap == 7 * 3);

        int ends = 0, timed = 0;
        for (const Ev& e : ev) if (e.kind == Ev::CallEnd) { ++ends; if (e.timedOut) ++timed; }
        CHECK(ends == 5 && timed == 1);       // only call 5 had no terminator
    }

    // =================== 3. Hand-built edge cases ===========================
    // 3a. Three identical headers make one call.
    {
        DmrRxDecoder d;
        auto e0 = hdr(d, 0, 4000001, 100);
        CHECK(e0.size() == 1 && e0[0].kind == Ev::CallStart && e0[0].src == 4000001 && e0[0].dst == 91);
        CHECK(hdr(d, 1, 4000001, 100).empty());
        CHECK(hdr(d, 2, 4000001, 101).empty());
        CHECK(d.inCall() && d.calls() == 1);
        auto a = aud(d, 3, 1, 160);
        CHECK(a.size() == 3 && a[0].kind == Ev::Frame);
        auto t = term(d, 4, 4000001, 220);
        CHECK(t.size() == 1 && t[0].kind == Ev::CallEnd && !t[0].timedOut && !d.inCall());
    }
    // 3b. Frames are passed through unchanged, 9 bytes each, in order.
    {
        DmrRxDecoder d;
        hdr(d, 0, 4000001, 0);
        auto a = aud(d, 1, 0x10, 60);
        CHECK(a.size() == 3);
        if (a.size() == 3) {
            const Bytes p = audioPayload(0x10);
            for (int k = 0; k < 3; ++k) CHECK(std::memcmp(a[k].frame, p.data() + 9 * k, 9) == 0);
        }
    }
    // 3c. Private call (FLCO 3) is reported as such.
    {
        DmrRxDecoder d;
        auto e = hdr(d, 0, 4000001, 0, 3111683, 3);
        CHECK(e.size() == 1 && e[0].flco == 3 && e[0].dst == 3111683);
    }
    // 3d. Audio with no header: implicit call; a later header replaces it.
    {
        DmrRxDecoder d;
        auto a = aud(d, 5, 1, 0);
        CHECK(a.size() == 4 && a[0].kind == Ev::CallStart && a[0].implicit && a[0].src == 0);
        auto h = hdr(d, 6, 4000002, 60);
        CHECK(h.size() == 2 && h[0].kind == Ev::CallEnd && h[0].timedOut && h[1].kind == Ev::CallStart && !h[1].implicit);
    }
    // 3e. A different caller's header ends the current call.
    {
        DmrRxDecoder d;
        hdr(d, 0, 4000001, 0); aud(d, 1, 1, 60);
        auto h = hdr(d, 2, 4000002, 120);
        CHECK(h.size() == 2 && h[0].kind == Ev::CallEnd && h[0].src == 4000001 && h[0].timedOut);
        CHECK(h[1].kind == Ev::CallStart && h[1].src == 4000002);
        // same caller, different destination also starts a new call
        auto h2 = hdr(d, 3, 4000002, 130, 92);
        CHECK(h2.size() == 2 && h2[1].dst == 92);
    }
    // 3f. Terminator with no call is ignored.
    {
        DmrRxDecoder d;
        CHECK(term(d, 0, 4000001, 0).empty());
    }
    // 3g. Time-out: measured from the last audio, not the header.
    {
        DmrRxDecoder d;
        hdr(d, 0, 4000001, 0); aud(d, 1, 1, 1000);
        d.tick(2999); CHECK(d.takeEvents().empty() && d.inCall());
        d.tick(3000); CHECK(d.takeEvents().empty() && d.inCall());          // exactly 2000 ms: not yet
        d.tick(3001);
        auto e = d.takeEvents();
        CHECK(e.size() == 1 && e[0].kind == Ev::CallEnd && e[0].timedOut && !d.inCall());
        d.tick(9000); CHECK(d.takeEvents().empty());                         // only once
    }
    // 3h. Sequence gaps: forward gap reported, backward jump resynchronised, wrap-around clean.
    {
        DmrRxDecoder d;
        hdr(d, 10, 4000001, 0);
        auto a = aud(d, 13, 1, 60);                    // 11 and 12 lost
        CHECK(a.size() == 4 && a[0].kind == Ev::Gap && a[0].lost == 2);
        CHECK(d.lostPackets() == 2);
        auto b = aud(d, 14, 2, 120);                   // in order again
        CHECK(b.size() == 3);
        auto c = aud(d, 3, 3, 180);                    // counter restarted
        CHECK(c.size() == 3 && d.resyncs() == 1 && d.lostPackets() == 2);
        DmrRxDecoder w;
        hdr(w, 0xFFFFFFFEu, 4000001, 0);
        auto x = aud(w, 0xFFFFFFFFu, 1, 60);
        auto y = aud(w, 0, 2, 120);
        CHECK(x.size() == 3 && y.size() == 3 && w.lostPackets() == 0 && w.resyncs() == 0);
    }
    // 3i. Routine-counter packets do not disturb the real-time sequence.
    {
        DmrRxDecoder d;
        hdr(d, 0, 4000001, 0);
        Rewind::Header h; h.type = Rewind::kKeepAlive; h.flags = 0; h.sequence = 777; h.length = 0;
        CHECK(!d.feed(h, nullptr, 10));                // not a media type
        auto a = aud(d, 1, 1, 60);
        CHECK(a.size() == 3 && d.lostPackets() == 0);
    }
    // 3j. Malformed packets are counted and ignored.
    {
        DmrRxDecoder d;
        CHECK(hdr(d, 0, 4000001, 0).size() == 1);
        push(d, Rewind::kAudioFrame, 1, 1, Bytes(26, 0), 10);
        push(d, Rewind::kAudioFrame, 1, 2, Bytes(28, 0), 20);
        push(d, Rewind::kVoiceHeader, 1, 3, Bytes(8, 0), 30);
        push(d, Rewind::kEmbeddedData, 0, 50, Bytes(8, 0), 40);
        Bytes bad(9, 0); bad[0] = 3;
        push(d, Rewind::kEmbeddedData, 0, 51, bad, 50);       // block number 3
        CHECK(d.malformed() == 5);
        CHECK(d.framesOut() == 0);
    }
    // 3k. reset() forgets the call and the sequence.
    {
        DmrRxDecoder d;
        hdr(d, 100, 4000001, 0); aud(d, 101, 1, 60);
        d.reset();
        CHECK(!d.inCall());
        auto e = hdr(d, 0, 4000002, 100);              // server counters restarted: no gap, no resync
        CHECK(e.size() == 1 && d.lostPackets() == 0 && d.resyncs() == 0);
    }
    // 3l. Alias, 8-bit, 9 characters in two blocks; block 4 alone is not enough.
    {
        DmrRxDecoder d;
        Bytes body = {'D','M','R',' ','U','S','E','R','1'};
        auto b = aliasBlocks(1, 9, body);
        CHECK(emb(d, 4, b[0], 0).empty());
        auto e = emb(d, 5, b[1], 1);
        CHECK(e.size() == 1 && e[0].kind == Ev::Alias && e[0].text == "DMR USER1");
        CHECK(emb(d, 4, b[0], 1000).empty());           // repeated alias: reported once
        CHECK(emb(d, 5, b[1], 1001).empty());
    }
    // 3m. Alias, UTF-16BE, 13 characters in four blocks.
    {
        DmrRxDecoder d;
        const std::string s = "ALIAS TEST #1";
        Bytes body; for (char c : s) { body.push_back(0); body.push_back(uint8_t(c)); }
        auto b = aliasBlocks(3, 13, body);
        CHECK(emb(d, 4, b[0], 0).empty() && emb(d, 5, b[1], 0).empty() && emb(d, 6, b[2], 0).empty());
        auto e = emb(d, 7, b[3], 0);
        CHECK(e.size() == 1 && e[0].text == s);
    }
    // 3m2. Long alias, 8-bit, 20 characters (length field above 15) in three blocks.
    {
        DmrRxDecoder d;
        const std::string s = "ABCDEFGHIJKLMNOPQRST";
        auto b = aliasBlocks(1, 20, Bytes(s.begin(), s.end()));
        CHECK(emb(d, 4, b[0], 0).empty() && emb(d, 5, b[1], 0).empty());
        auto e = emb(d, 6, b[2], 0);
        CHECK(e.size() == 1 && e[0].text == s);
    }
    // 3n. Alias with a non-ASCII character: Latin-1 e-acute and UTF-16 e-acute both give UTF-8.
    {
        DmrRxDecoder d;
        auto b = aliasBlocks(1, 4, Bytes{'J','o','s',0xE9});
        auto e = emb(d, 4, b[0], 0);
        CHECK(e.size() == 1 && e[0].text == "Jos\xC3\xA9");
        DmrRxDecoder d2;
        auto b2 = aliasBlocks(3, 3, Bytes{0,'J', 0,'o', 0x00,0xE9});
        auto e2 = emb(d2, 4, b2[0], 0);
        CHECK(e2.size() == 1 && e2[0].text == "Jo\xC3\xA9");
    }
    // 3o. 7-bit packed alias is not decoded; empty text gives no event.
    {
        DmrRxDecoder d;
        auto b = aliasBlocks(0, 5, Bytes{1,2,3,4,5});
        CHECK(emb(d, 4, b[0], 0).empty());
        auto z = aliasBlocks(1, 0, Bytes{});
        CHECK(emb(d, 4, z[0], 0).empty());
    }
    // 3p. A new alias replaces the old one; the same alias is reported again after a call ends.
    {
        DmrRxDecoder d;
        auto a1 = aliasBlocks(1, 3, Bytes{'A','B','C'});
        auto a2 = aliasBlocks(1, 3, Bytes{'X','Y','Z'});
        CHECK(emb(d, 4, a1[0], 0).size() == 1);
        auto e = emb(d, 4, a2[0], 10);
        CHECK(e.size() == 1 && e[0].text == "XYZ");
        hdr(d, 0, 4000001, 20); term(d, 1, 4000001, 80);
        auto again = emb(d, 4, a2[0], 90);
        CHECK(again.size() == 1 && again[0].text == "XYZ");
    }
    // 3q. Blocks of one call's alias never complete the next call's alias (seen live:
    // "M7HQE 3NP", the old first block with the new talker's second block).
    {
        DmrRxDecoder d;
        const std::string s1 = "FIRSTCALL", s2 = "SECONDTWO";
        auto b1 = aliasBlocks(1, 9, Bytes(s1.begin(), s1.end()));
        auto b2 = aliasBlocks(1, 9, Bytes(s2.begin(), s2.end()));
        hdr(d, 0, 4000001, 0);
        CHECK(emb(d, 4, b1[0], 1).empty());
        auto e1 = emb(d, 5, b1[1], 2);
        CHECK(e1.size() == 1 && e1[0].text == s1);
        term(d, 1, 4000001, 80);
        hdr(d, 2, 4000002, 100);
        CHECK(emb(d, 5, b2[1], 101).empty());           // block 5 alone: no mixed alias
        CHECK(emb(d, 4, b2[0], 102).empty());           // block 4 restarts the alias ...
        auto e2 = emb(d, 5, b2[1], 103);                // ... and the repeated block 5 completes it
        CHECK(e2.size() == 1 && e2[0].text == s2);
        // the same after a call that timed out instead of ending with a terminator
        DmrRxDecoder t;
        hdr(t, 0, 4000001, 0);
        emb(t, 4, b1[0], 1); emb(t, 5, b1[1], 2);
        t.tick(5000);
        t.takeEvents();
        hdr(t, 1, 4000002, 5100);
        CHECK(emb(t, 5, b2[1], 5101).empty());
        CHECK(emb(t, 4, b2[0], 5102).empty());
        auto e3 = emb(t, 5, b2[1], 5103);
        CHECK(e3.size() == 1 && e3[0].text == s2);
    }

    // 3z. Which holes are holes in the audio (Event::audioGap)? Only those may be
    //     concealed. Lost header copies or a lost terminator between two calls
    //     are not audio.
    {
        // a hole inside the audio of a call: audioGap
        DmrRxDecoder d;
        hdr(d, 0, 4000001, 0); hdr(d, 1, 4000001, 0); hdr(d, 2, 4000001, 0);
        aud(d, 3, 1, 60);
        auto a = aud(d, 5, 2, 180);                    // 4 lost
        CHECK(a.size() == 4 && a[0].kind == Ev::Gap && a[0].lost == 1 && a[0].audioGap);
        // the last audio packet lost, revealed by the terminator: not filled
        auto t = term(d, 7, 4000001, 300);             // 6 lost
        CHECK(t.size() == 2 && t[0].kind == Ev::Gap && t[0].lost == 1 && !t[0].audioGap && t[1].kind == Ev::CallEnd);
        // header copies of the next call lost, revealed by a header: not filled
        auto h = hdr(d, 10, 4000002, 5000);            // 8 and 9 lost
        CHECK(h.size() == 2 && h[0].kind == Ev::Gap && h[0].lost == 2 && !h[0].audioGap && h[1].kind == Ev::CallStart);
        // header copies lost before the first audio of the call: not filled (nothing to continue)
        auto a2 = aud(d, 13, 3, 5060);                 // 11 and 12 lost
        CHECK(a2.size() == 4 && a2[0].kind == Ev::Gap && a2[0].lost == 2 && !a2[0].audioGap);
        // from the second audio packet on, a hole is an audio hole again
        auto a3 = aud(d, 15, 4, 5180);
        CHECK(a3.size() == 4 && a3[0].kind == Ev::Gap && a3[0].audioGap);
    }
    {
        // terminator and all three headers of the next call lost; the old call has timed out:
        // the audio starts a call with no header, and the hole is not an audio hole
        DmrRxDecoder d;
        hdr(d, 0, 4000001, 0); aud(d, 1, 1, 60); aud(d, 2, 2, 120);
        d.tick(4000);
        auto e = d.takeEvents();
        CHECK(e.size() == 1 && e[0].kind == Ev::CallEnd && e[0].timedOut);
        auto a = aud(d, 7, 3, 5000);                   // 3 (terminator), 4, 5, 6 (headers) lost
        CHECK(a.size() == 5 && a[0].kind == Ev::Gap && a[0].lost == 4 && !a[0].audioGap &&
              a[1].kind == Ev::CallStart && a[1].implicit);
        // a lost terminator revealed by the next call's header while the old call is still open
        DmrRxDecoder g;
        hdr(g, 0, 4000001, 0); aud(g, 1, 1, 60);
        auto h = hdr(g, 3, 4000002, 500);              // 2 (terminator) lost
        CHECK(h.size() == 3 && h[0].kind == Ev::Gap && !h[0].audioGap &&
              h[1].kind == Ev::CallEnd && h[2].kind == Ev::CallStart);
    }

    std::printf("test_dmr_rx_decoder: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
