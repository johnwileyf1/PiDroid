// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/dmr/RewindSession.h
//
// RewindSession -- the login and keepalive logic of a BrandMeister Open DMR
// Terminal connection, as a plain state machine. No Qt, no sockets, no clock:
// the caller passes the time in milliseconds and sends the packets it takes
// out with takeOutgoing(). DmrNetwork (Qt) is a thin wrapper around this.
//
// Sequence (BrandMeister Open DMR Terminal protocol, as observed on the wire):
//   send KEEP_ALIVE -> server CHALLENGE -> send AUTHENTICATION (SHA-256 of
//   challenge bytes + password) -> any server KEEP_ALIVE means accepted ->
//   send SUBSCRIPTION (only if a talkgroup is set) -> KEEP_ALIVE every 5 s.
// The server may send more than one KEEP_ALIVE per ours, so they are never
// matched one for one.
//
// Limits (from the example client [ref-impl] and our captures [capture]):
// login time-out 5 s, 3 attempts, keepalive 5 s. The 15 s silence limit is
// [assumed]: the server sends a KEEP_ALIVE every 5.0 s, so 3 missed means gone.
//
// Safety: after a rejected password the session fails and stays failed. The
// caller must not retry a BadPassword automatically; repeated wrong logins
// against a live master are exactly what gets an account blocked.
//
// The password is held in memory only and is never put in a packet, a log
// line or an error text here. The SHA-256 function is supplied by the caller
// (Qt's QCryptographicHash in the program).

#pragma once

#include "dmr/RewindPacket.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace PiDroid {

class RewindSession
{
public:
    // Writes 32 bytes to `out` for the `len` bytes at `data`.
    using DigestFn = std::function<void(const uint8_t* data, std::size_t len, uint8_t* out)>;

    struct Config {
        uint32_t    dmrId             = 0;
        std::string password;
        std::string description       = "PiDroid";   // application name and version only
        uint32_t    talkgroup         = 0;           // 0 = do not subscribe (listen-only)
        uint32_t    keepAliveMs       = 5000;
        uint32_t    loginTimeoutMs    = 5000;
        uint32_t    maxAttempts       = 3;
        uint32_t    silenceMs         = 15000;
    };

    enum class State { Idle, LoggingIn, Connected, Failed, Closed };
    enum class Fail  { None, NoResponse, BadPassword, ServerClosed, Silent };
    enum class Rx    { Ignored, Handled, Unhandled };

    RewindSession(const Config& cfg, DigestFn digest)
        : cfg_(cfg), digest_(std::move(digest)) {}

    // Start (or restart after a failure) a login. Resets the sequence counter.
    void begin(uint64_t nowMs)
    {
        state_ = State::LoggingIn;
        fail_ = Fail::None;
        seq_ = 0;
        auths_ = 0;
        timeouts_ = 0;
        subscribed_ = false;
        out_.clear();
        lastRx_ = nowMs;
        sendKeepAlive();
        loginDeadline_ = nowMs + cfg_.loginTimeoutMs;
    }

    // One datagram that already passed the "from the server address" check.
    Rx onPacket(const uint8_t* data, std::size_t len, uint64_t nowMs)
    {
        Rewind::Header h;
        const uint8_t* pl = nullptr;
        if (!Rewind::parse(data, len, h, pl)) return Rx::Ignored;
        if (state_ != State::LoggingIn && state_ != State::Connected) return Rx::Ignored;
        lastRx_ = nowMs;

        switch (h.type) {
        case Rewind::kChallenge:
            if (state_ == State::Connected) {          // server dropped our login: start over
                state_ = State::LoggingIn;
                auths_ = 0;
                subscribed_ = false;
            }
            if (auths_ >= cfg_.maxAttempts) { fail(Fail::BadPassword); return Rx::Handled; }
            sendAuthentication(pl, h.length);
            ++auths_;
            loginDeadline_ = nowMs + cfg_.loginTimeoutMs;
            return Rx::Handled;

        case Rewind::kKeepAlive:
            if (state_ == State::LoggingIn && auths_ > 0) {
                state_ = State::Connected;
                nextKeepAlive_ = nowMs + cfg_.keepAliveMs;
                if (cfg_.talkgroup != 0)
                    out_.push_back(Rewind::buildSubscription(seq_++, Rewind::kSubscribeGroupVoice,
                                                             cfg_.talkgroup));
            }
            return Rx::Handled;

        case Rewind::kSubscription:
            subscribed_ = true;
            return Rx::Handled;

        case Rewind::kClose:
            fail(Fail::ServerClosed);
            return Rx::Handled;

        default:
            lastUnhandled_ = h.type;
            return Rx::Unhandled;
        }
    }

    // Call at least every 100 ms or so.
    void tick(uint64_t nowMs)
    {
        if (state_ == State::LoggingIn) {
            if (nowMs >= loginDeadline_) {
                if (++timeouts_ >= cfg_.maxAttempts) { fail(Fail::NoResponse); return; }
                sendKeepAlive();
                loginDeadline_ = nowMs + cfg_.loginTimeoutMs;
            }
        } else if (state_ == State::Connected) {
            if (nowMs - lastRx_ > cfg_.silenceMs) { fail(Fail::Silent); return; }
            if (nowMs >= nextKeepAlive_) {
                sendKeepAlive();
                nextKeepAlive_ = nowMs + cfg_.keepAliveMs;
            }
        }
    }

    // Orderly logout. Queues CLOSE if a login is in progress or up.
    void close()
    {
        if (state_ == State::LoggingIn || state_ == State::Connected)
            out_.push_back(Rewind::buildClose(seq_++));
        state_ = State::Closed;
    }

    std::vector<std::vector<uint8_t>> takeOutgoing()
    {
        std::vector<std::vector<uint8_t>> r;
        r.swap(out_);
        return r;
    }

    State    state() const        { return state_; }
    Fail     failReason() const   { return fail_; }
    bool     connected() const    { return state_ == State::Connected; }
    bool     subscribed() const   { return subscribed_; }
    uint16_t lastUnhandledType() const { return lastUnhandled_; }
    uint32_t authAttempts() const { return auths_; }

    // Seconds since anything valid arrived from the server.
    int staleSeconds(uint64_t nowMs) const
    {
        return nowMs >= lastRx_ ? int((nowMs - lastRx_) / 1000) : 0;
    }

private:
    void sendKeepAlive()
    {
        out_.push_back(Rewind::buildKeepAlive(seq_++, cfg_.dmrId, cfg_.description));
    }

    void sendAuthentication(const uint8_t* challenge, std::size_t n)
    {
        std::vector<uint8_t> in(challenge, challenge + n);
        in.insert(in.end(), cfg_.password.begin(), cfg_.password.end());
        uint8_t dg[Rewind::kDigestSize] = {0};
        digest_(in.data(), in.size(), dg);
        out_.push_back(Rewind::buildAuthentication(seq_++, dg));
    }

    void fail(Fail why) { state_ = State::Failed; fail_ = why; }

    Config      cfg_;
    DigestFn    digest_;
    State       state_ = State::Idle;
    Fail        fail_ = Fail::None;
    uint32_t    seq_ = 0;
    uint32_t    auths_ = 0;
    uint32_t    timeouts_ = 0;
    bool        subscribed_ = false;
    uint16_t    lastUnhandled_ = 0;
    uint64_t    lastRx_ = 0;
    uint64_t    loginDeadline_ = 0;
    uint64_t    nextKeepAlive_ = 0;
    std::vector<std::vector<uint8_t>> out_;
};

}  // namespace PiDroid
