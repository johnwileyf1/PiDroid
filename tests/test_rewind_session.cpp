// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Tests the BrandMeister terminal login and keepalive logic
//           (include/dmr/RewindSession.h) with a hand-driven fake server and a
//           simulated clock: normal login, subscription, keepalives, wrong
//           password (stops after 3 attempts and stays stopped), no answer,
//           silence, server close, orderly close, restart, and that the
//           password never appears in any packet. The digest function is a
//           recording stub, so the test shows exactly which bytes the session
//           hands to SHA-256 (challenge, then password).
// Usage   : test_rewind_session        (exit status 0 = pass)

#include "dmr/RewindSession.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace PiDroid;
using Bytes = std::vector<uint8_t>;

static int g_checks = 0, g_fail = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fail; \
    std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static Bytes hex(const char* s)
{
    Bytes v;
    for (; s[0] && s[1]; s += 2) {
        char b[3] = {s[0], s[1], 0};
        v.push_back(uint8_t(std::strtoul(b, nullptr, 16)));
    }
    return v;
}

static const char* kPassword = "s3cretPW";
static Bytes g_digestInput;                       // what the session hashed last

static void stubDigest(const uint8_t* d, std::size_t n, uint8_t* out)
{
    g_digestInput.assign(d, d + n);
    for (int i = 0; i < 32; ++i) out[i] = uint8_t(0xB0 + i);
}

static RewindSession::Config cfg(uint32_t tg)
{
    RewindSession::Config c;
    c.dmrId = 3111683;
    c.password = kPassword;
    c.description = "PiDroid 2.0-dev";
    c.talkgroup = tg;
    return c;
}

// Server-side packets (server sequence numbers are its own; the session ignores them).
static Bytes srvChallenge()   { return hex("524557494e44303102000000000000000400c56ebe98"); }
static Bytes srvKeepAlive()   { return hex("524557494e44303100000000010000000000"); }
static Bytes srvSubEcho()     { return hex("524557494e44303101090000020000000000"); }
static Bytes srvClose()       { return hex("524557494e44303101000000030000000000"); }
static Bytes srvOther()       { return hex("524557494e44303110" "0a000004000000" "0000"); }  // type 0x0a10

static RewindSession::Rx feed(RewindSession& s, const Bytes& b, uint64_t t)
{
    return s.onPacket(b.data(), b.size(), t);
}

static bool containsBytes(const Bytes& hay, const std::string& needle)
{
    if (needle.empty() || hay.size() < needle.size()) return false;
    for (std::size_t i = 0; i + needle.size() <= hay.size(); ++i)
        if (std::memcmp(hay.data() + i, needle.data(), needle.size()) == 0) return true;
    return false;
}

int main()
{
    using S = RewindSession::State;
    using F = RewindSession::Fail;
    using R = RewindSession::Rx;

    // ---- 1. Normal login with a talkgroup -------------------------------
    {
        RewindSession s(cfg(91), stubDigest);
        CHECK(s.state() == S::Idle);
        s.begin(1000);
        CHECK(s.state() == S::LoggingIn);
        auto out = s.takeOutgoing();
        CHECK(out.size() == 1);
        // exactly the KEEP_ALIVE seen in the 12:05 probe
        CHECK(out[0] == hex("524557494e44303100000000000000001400"
                            "037b2f0021506944726f696420322e302d646576"));

        CHECK(feed(s, srvChallenge(), 1040) == R::Handled);
        out = s.takeOutgoing();
        CHECK(out.size() == 1);
        // digest input = challenge bytes, then password bytes, nothing else
        Bytes want = hex("c56ebe98");
        want.insert(want.end(), kPassword, kPassword + std::strlen(kPassword));
        CHECK(g_digestInput == want);
        // AUTHENTICATION: type 3, sequence 1, length 32, stub digest bytes
        CHECK(Bytes(out[0].begin(), out[0].begin() + 18) ==
              hex("524557494e44303103000000010000002000"));
        CHECK(out[0].size() == 50 && out[0][18] == 0xB0 && out[0][49] == 0xCF);
        CHECK(!s.connected());

        // the capture showed two server KEEP_ALIVEs after authentication
        CHECK(feed(s, srvKeepAlive(), 1100) == R::Handled);
        CHECK(s.connected() && s.state() == S::Connected);
        out = s.takeOutgoing();
        CHECK(out.size() == 1);                           // SUBSCRIPTION group voice TG 91
        CHECK(out[0] == hex("524557494e44303101090000020000000800" "070000005b000000"));
        CHECK(feed(s, srvKeepAlive(), 1101) == R::Handled);
        CHECK(s.connected() && s.takeOutgoing().empty()); // second one changes nothing

        CHECK(!s.subscribed());
        CHECK(feed(s, srvSubEcho(), 1130) == R::Handled);
        CHECK(s.subscribed());

        // our keepalive goes out 5 s after login completed, and every 5 s after
        s.tick(5099); CHECK(s.takeOutgoing().empty());
        s.tick(6100);
        out = s.takeOutgoing();
        CHECK(out.size() == 1);
        CHECK(out[0][8] == 0x00 && out[0][9] == 0x00 && out[0][12] == 3);   // KEEP_ALIVE, seq 3
        s.tick(7000); CHECK(s.takeOutgoing().empty());
        s.tick(11100);
        CHECK(s.takeOutgoing().size() == 1);

        // the server keeps talking, so no silence failure at 20 s
        feed(s, srvKeepAlive(), 16000);
        s.tick(20000);
        CHECK(s.connected());
        CHECK(s.staleSeconds(20000) == 4);
    }

    // ---- 2. Talkgroup 0 = listen-only, no subscription ---------------------
    {
        RewindSession s(cfg(0), stubDigest);
        s.begin(0); s.takeOutgoing();
        feed(s, srvChallenge(), 10); s.takeOutgoing();
        feed(s, srvKeepAlive(), 20);
        CHECK(s.connected());
        CHECK(s.takeOutgoing().empty());
    }

    // ---- 3. Wrong password: three attempts, then stop for good --------------
    {
        RewindSession s(cfg(91), stubDigest);
        s.begin(0); s.takeOutgoing();
        int authsSent = 0;
        for (int i = 0; i < 3; ++i) {
            feed(s, srvChallenge(), 100 + 100 * i);       // server refuses by challenging again
            auto o = s.takeOutgoing();
            authsSent += int(o.size());
            CHECK(s.state() == S::LoggingIn);
        }
        CHECK(authsSent == 3 && s.authAttempts() == 3);
        feed(s, srvChallenge(), 500);                     // fourth challenge
        CHECK(s.state() == S::Failed && s.failReason() == F::BadPassword);
        CHECK(s.takeOutgoing().empty());                  // no fourth attempt
        s.tick(100000);
        CHECK(s.takeOutgoing().empty());                  // and nothing later either
        feed(s, srvChallenge(), 100100);
        CHECK(s.takeOutgoing().empty() && s.failReason() == F::BadPassword);
    }

    // ---- 4. No answer: three KEEP_ALIVEs 5 s apart, then NoResponse ---------
    {
        RewindSession s(cfg(91), stubDigest);
        s.begin(0);
        CHECK(s.takeOutgoing().size() == 1);
        s.tick(4999); CHECK(s.takeOutgoing().empty());
        s.tick(5000); CHECK(s.takeOutgoing().size() == 1 && s.state() == S::LoggingIn);
        s.tick(10000); CHECK(s.takeOutgoing().size() == 1 && s.state() == S::LoggingIn);
        s.tick(15000);
        CHECK(s.state() == S::Failed && s.failReason() == F::NoResponse);
        CHECK(s.takeOutgoing().empty());
    }

    // ---- 5. Silence after login: Failed(Silent) once past 15 s --------------
    {
        RewindSession s(cfg(0), stubDigest);
        s.begin(0); s.takeOutgoing();
        feed(s, srvChallenge(), 10); s.takeOutgoing();
        feed(s, srvKeepAlive(), 20);
        s.takeOutgoing();
        for (uint64_t t = 100; t <= 15000; t += 100) s.tick(t);
        s.tick(15020);
        CHECK(s.connected());                             // exactly 15 s of quiet is still allowed
        s.tick(15021);
        CHECK(s.state() == S::Failed && s.failReason() == F::Silent);
        CHECK(s.staleSeconds(15021) == 15);
    }

    // ---- 6. Junk and out-of-order packets are ignored ------------------------
    {
        RewindSession s(cfg(91), stubDigest);
        CHECK(feed(s, srvChallenge(), 5) == R::Ignored);  // before begin()
        s.begin(10); s.takeOutgoing();
        Bytes junk = srvChallenge(); junk[0] = 'X';
        CHECK(feed(s, junk, 20) == R::Ignored);
        CHECK(s.takeOutgoing().empty() && s.state() == S::LoggingIn);
        CHECK(feed(s, srvKeepAlive(), 30) == R::Handled); // KEEP_ALIVE before we authenticated
        CHECK(s.state() == S::LoggingIn && s.takeOutgoing().empty());
        CHECK(s.staleSeconds(2030) == 2);
        CHECK(feed(s, srvOther(), 40) == R::Unhandled);
        CHECK(s.lastUnhandledType() == 0x0A10);
        CHECK(s.state() == S::LoggingIn);
    }

    // ---- 7. Server CLOSE ---------------------------------------------------
    {
        RewindSession s(cfg(0), stubDigest);
        s.begin(0); s.takeOutgoing();
        feed(s, srvChallenge(), 10); s.takeOutgoing();
        feed(s, srvKeepAlive(), 20);
        feed(s, srvClose(), 30);
        CHECK(s.state() == S::Failed && s.failReason() == F::ServerClosed);
    }

    // ---- 8. Orderly close, then silence from the session --------------------
    {
        RewindSession s(cfg(0), stubDigest);
        s.begin(0); s.takeOutgoing();
        feed(s, srvChallenge(), 10); s.takeOutgoing();
        feed(s, srvKeepAlive(), 20); s.takeOutgoing();
        s.close();
        auto o = s.takeOutgoing();
        CHECK(o.size() == 1 && o[0][8] == 0x01 && o[0][9] == 0x00 && o[0].size() == 18);
        CHECK(s.state() == S::Closed);
        s.tick(99999);
        CHECK(s.takeOutgoing().empty());
        CHECK(feed(s, srvKeepAlive(), 100000) == R::Ignored);
        s.close();                                        // second close sends nothing
        CHECK(s.takeOutgoing().empty());
    }

    // ---- 9. Restart after a failure starts clean ----------------------------
    {
        RewindSession s(cfg(91), stubDigest);
        s.begin(0); s.takeOutgoing();
        s.tick(5000); s.tick(10000); s.tick(15000);
        CHECK(s.state() == S::Failed);
        s.takeOutgoing();
        s.begin(20000);
        CHECK(s.state() == S::LoggingIn && s.failReason() == F::None);
        auto o = s.takeOutgoing();
        CHECK(o.size() == 1 && o[0][12] == 0 && o[0][13] == 0);   // sequence back to 0
        CHECK(s.authAttempts() == 0);
    }

    // ---- 10. Server re-challenges a live session: log in again --------------
    {
        RewindSession s(cfg(91), stubDigest);
        s.begin(0); s.takeOutgoing();
        feed(s, srvChallenge(), 10); s.takeOutgoing();
        feed(s, srvKeepAlive(), 20); s.takeOutgoing();
        CHECK(s.connected());
        feed(s, srvChallenge(), 9000);
        CHECK(s.state() == S::LoggingIn);
        CHECK(s.takeOutgoing().size() == 1);              // new AUTHENTICATION
        feed(s, srvKeepAlive(), 9050);
        CHECK(s.connected());
        CHECK(s.takeOutgoing().size() == 1);              // subscribes again
    }

    // ---- 11. The password never appears in any packet we send ---------------
    {
        RewindSession s(cfg(91), stubDigest);
        s.begin(0);
        Bytes all;
        auto grab = [&](){ for (auto& p : s.takeOutgoing()) all.insert(all.end(), p.begin(), p.end()); };
        grab();
        feed(s, srvChallenge(), 10); grab();
        feed(s, srvKeepAlive(), 20); grab();
        s.tick(6000); grab();
        s.close(); grab();
        CHECK(all.size() > 100);
        CHECK(!containsBytes(all, kPassword));
    }

    std::printf("test_rewind_session: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
