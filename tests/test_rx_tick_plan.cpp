// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Tests the order keeping of the decode thread
//           (include/core/RxTickPlan.h) with a model of the vocoder chip that
//           answers one or two ticks after a request, in order, and can lose a
//           reply. Checks that real frames and fills are played in the order
//           the frames were taken, for every kind of fill, that a fill never
//           slows the queue down, and that a lost reply mends itself.
// Usage   : test_rx_tick_plan            (exit 0 = pass)

#include "core/RxTickPlan.h"

#include <cstdio>
#include <deque>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace PiDroid;

static int g_checks = 0, g_fail = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fail; \
    std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

struct Frame { uint8_t kind; int id; };

// The decode thread's tick, with a model chip. `latency` = ticks from a request
// to the tick in which its reply can be read (1 = the next tick, as on the Pi).
struct Sim {
    RxTickPlan plan;
    int latency = 1;
    std::set<int> lose;                              // ids whose reply never comes
    std::deque<std::pair<int, int>> chip;            // (tick the reply is ready, id)
    std::vector<std::string> out;                    // what was played, in order
    std::vector<int> playedAtTick;                   // tick of each entry of out
    int tick = 0;
    int ticksToDrain = -1;                           // tick at which the last frame was taken

    void oneTick(std::deque<Frame>& q)
    {
        plan.beginTick();
        if (!q.empty()) {
            const Frame f = q.front(); q.pop_front();
            if (plan.onDequeued(f.kind)) {
                if (!lose.count(f.id)) chip.push_back({tick + latency, f.id});
            }
            if (q.empty()) ticksToDrain = tick;
        }
        if (!chip.empty() && chip.front().first <= tick) {       // one reply per tick, as getAudio()
            const int id = chip.front().second; chip.pop_front();
            const uint8_t k = plan.onReply();
            out.push_back((k == RxTickPlan::FeedAndPitch ? "F" : "D") + std::to_string(id));
            playedAtTick.push_back(tick);
        }
        for (uint8_t f = plan.nextFill(); f != RxTickPlan::kNone; f = plan.nextFill()) {
            out.push_back(f == RxTickPlan::Pitch ? "P" : "S");
            playedAtTick.push_back(tick);
        }
        ++tick;
    }

    void run(const std::vector<Frame>& frames, int extraTicks = 12)
    {
        std::deque<Frame> q(frames.begin(), frames.end());
        while (!q.empty()) oneTick(q);
        for (int i = 0; i < extraTicks; ++i) oneTick(q);
    }

    std::string joined() const
    {
        std::string s;
        for (const std::string& e : out) { if (!s.empty()) s += ' '; s += e; }
        return s;
    }
};

static std::vector<Frame> seq(const char* pattern)
{
    // d = received frame, p = pitch fill, s = silence fill, f = old mode 3 (feed and pitch)
    std::vector<Frame> v; int id = 0;
    for (const char* c = pattern; *c; ++c) {
        if (*c == 'd') v.push_back({RxTickPlan::Decode, id++});
        else if (*c == 'p') v.push_back({RxTickPlan::Pitch, -1});
        else if (*c == 's') v.push_back({RxTickPlan::Silence, -1});
        else if (*c == 'f') v.push_back({RxTickPlan::FeedAndPitch, id++});
    }
    return v;
}

int main()
{
    std::printf("1: received frames only\n");
    for (int lat : {1, 2}) {
        Sim s; s.latency = lat;
        s.run(seq("dddddd"));
        CHECK(s.joined() == "D0 D1 D2 D3 D4 D5");
        CHECK(s.plan.lostReplies() == 0 && s.plan.pending() == 0);
        CHECK(s.ticksToDrain == 5);                               // one frame per tick, never slower
    }

    std::printf("2: one lost packet, pitch fill, chip left alone (mode 4)\n");
    for (int lat : {1, 2}) {
        Sim s; s.latency = lat;
        s.run(seq("dddpppddd"));
        CHECK(s.joined() == "D0 D1 D2 P P P D3 D4 D5");           // fills between the frames around the hole
        CHECK(s.plan.lostReplies() == 0 && s.plan.pending() == 0);
        CHECK(s.ticksToDrain == 8);                               // the fills did not hold the queue up
    }

    std::printf("3: silence fill (mode 1)\n");
    for (int lat : {1, 2}) {
        Sim s; s.latency = lat;
        s.run(seq("ddsssdd"));
        CHECK(s.joined() == "D0 D1 S S S D2 D3");
        CHECK(s.ticksToDrain == 6);
    }

    std::printf("4: repeat sent to the chip, pitch fill played\n");
    for (int lat : {1, 2}) {
        Sim s; s.latency = lat;
        s.run(seq("ddfffdd"));
        CHECK(s.joined() == "D0 D1 F2 F3 F4 D5 D6");
        CHECK(s.plan.lostReplies() == 0);
    }

    std::printf("5: three packets lost in a row, and holes close together\n");
    {
        Sim s;
        s.run(seq("ddpppppppppddpppdpppd"));
        CHECK(s.joined() == "D0 D1 P P P P P P P P P D2 D3 P P P D4 P P P D5");
    }

    std::printf("6: a fill with nothing before it is played at once\n");
    {
        Sim s;
        s.run(seq("pppdd"));
        CHECK(s.joined() == "P P P D0 D1");
        CHECK(s.playedAtTick.size() == 5 && s.playedAtTick[0] == 0 && s.playedAtTick[1] == 1);
    }

    std::printf("7: a fill is played in the tick its turn comes, not later\n");
    {
        Sim s;                                                    // latency 1: reply to D1 is read in tick 2
        s.run(seq("ddppp"));
        // out: D0 (tick 1), D1 (tick 2), P (tick 2), P (tick 3), P (tick 4)
        CHECK(s.joined() == "D0 D1 P P P");
        CHECK(s.playedAtTick.size() == 5 && s.playedAtTick[1] == 2 && s.playedAtTick[2] == 2 &&
              s.playedAtTick[3] == 3 && s.playedAtTick[4] == 4);
    }
    {
        Sim s; s.latency = 2;                                     // two-deep: reply to D1 is read in tick 3
        s.run(seq("ddppp"));
        // the first two fills wait for D1 and come out together with it; nothing is lost or reordered
        CHECK(s.joined() == "D0 D1 P P P");
        CHECK(s.playedAtTick.size() == 5 && s.playedAtTick[1] == 3 && s.playedAtTick[2] == 3 &&
              s.playedAtTick[3] == 3 && s.playedAtTick[4] == 4);
    }

    std::printf("8: a chip reply that never comes\n");
    {
        Sim s;
        s.lose.insert(1);                                         // the reply to frame 1 is lost
        s.run(seq("ddddpppdddpppdd"));
        // Frame 1 is never played. The first hole after it still sorts itself out: the
        // fills come after the frame before the hole and before the frame after it.
        const std::string j = s.joined();
        CHECK(j == "D0 D2 D3 P P P D4 D5 D6 P P P D7 D8");
        CHECK(s.plan.lostReplies() == 1);
        CHECK(s.plan.pending() == 0);
    }
    {
        Sim s;                                                    // the last frame before a hole is the one lost
        s.lose.insert(2);
        s.run(seq("dddpppddd"));
        CHECK(s.joined() == "D0 D1 P P P D3 D4 D5");
        CHECK(s.plan.lostReplies() == 1);
    }

    std::printf("9: a reply nobody asked for is played, and nothing breaks\n");
    {
        RxTickPlan p;
        p.beginTick();
        CHECK(p.onReply() == RxTickPlan::Decode);
        CHECK(p.nextFill() == RxTickPlan::kNone);
        CHECK(p.pending() == 0 && p.lostReplies() == 0);
        CHECK(!p.onDequeued(RxTickPlan::Pitch));
        CHECK(p.onReply() == RxTickPlan::Decode);                 // a stray reply does not consume the fill
        CHECK(p.nextFill() == RxTickPlan::Pitch);
        CHECK(p.nextFill() == RxTickPlan::kNone);
    }

    std::printf("10: open chip requests are capped, unknown kinds are treated as received frames\n");
    {
        RxTickPlan p;
        for (int i = 0; i < 20; ++i) { p.beginTick(); CHECK(p.onDequeued(RxTickPlan::Decode)); }
        CHECK(p.openRequests() == RxTickPlan::kMaxInflight);
        CHECK(p.lostReplies() == 20 - RxTickPlan::kMaxInflight);
        p.reset();
        CHECK(p.pending() == 0 && p.openRequests() == 0);
        CHECK(p.onDequeued(77));                                  // goes to the chip
        CHECK(p.onReply() == RxTickPlan::Decode);
        CHECK(RxTickPlan::goesToChip(RxTickPlan::Decode) && RxTickPlan::goesToChip(RxTickPlan::FeedAndPitch));
        CHECK(!RxTickPlan::goesToChip(RxTickPlan::Silence) && !RxTickPlan::goesToChip(RxTickPlan::Pitch));
    }

    std::printf("11: a long run, mixed, both chip latencies: order always equals the order taken\n");
    for (int lat : {1, 2}) {
        std::vector<Frame> fr; std::string expect; int id = 0; unsigned r = 12345;
        for (int i = 0; i < 4000; ++i) {
            r = r * 1664525u + 1013904223u;
            if ((r >> 16) % 100 < 16) {                           // a lost packet: 3 fills
                const bool pitch = ((r >> 8) & 1) != 0;
                for (int k = 0; k < 3; ++k) { fr.push_back({pitch ? uint8_t(RxTickPlan::Pitch) : uint8_t(RxTickPlan::Silence), -1}); expect += pitch ? "P " : "S "; }
            } else {
                for (int k = 0; k < 3; ++k) { fr.push_back({RxTickPlan::Decode, id}); expect += "D" + std::to_string(id) + " "; ++id; }
            }
        }
        if (!expect.empty()) expect.pop_back();
        Sim s; s.latency = lat;
        s.run(fr);
        CHECK(s.joined() == expect);
        CHECK(s.plan.lostReplies() == 0 && s.plan.pending() == 0);
        CHECK(s.ticksToDrain == int(fr.size()) - 1);
    }

    std::printf("test_rx_tick_plan: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
