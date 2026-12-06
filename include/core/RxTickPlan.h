// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/core/RxTickPlan.h
//
// Keeps the audio of the decode thread in order. Free of Qt; tested on its own
// (tests/test_rx_tick_plan.cpp).
//
// The decode thread (RxSession) takes one queued frame every 20 ms. A frame is
// one of four kinds:
//   Decode        a received frame: sent to the vocoder chip, its reply played
//   Silence       a lost frame, played as 20 ms of silence (no chip request)
//   FeedAndPitch  a lost frame whose repeat is sent to the chip again, its
//                 reply thrown away and the pitch continuation played instead
//   Pitch         a lost frame, played as pitch continuation; the chip is left
//                 alone (the way DMR conceals loss)
// The chip answers one or two ticks after a request, in the order asked. A
// fill that does not come from the chip (Silence, Pitch) must still be played
// AFTER the reply to the frame before it and BEFORE the reply to the frame
// after it. This class remembers the order in which frames were taken and
// says, per tick:
//   beginTick()    once at the top of every tick
//   onDequeued(k)  a frame was taken from the queue; true if it goes to the chip
//   onReply()      the chip delivered a reply; which kind of request it answers
//   nextFill()     call until it returns kNone: the fills whose turn has come
// A fill never holds up the frames behind it: the chip keeps getting one
// request per tick, and the fill is played as soon as the replies ahead of it
// are in. If a reply never comes (it should not happen), the chip requests
// still open three ticks after the last one was sent are given up, counted,
// and the fills behind them are released, so the order mends itself at the
// next lost packet.

#pragma once

#include <cstdint>
#include <deque>

namespace PiDroid {

class RxTickPlan {
public:
    enum Kind : uint8_t { Decode = 0, Silence = 1, FeedAndPitch = 2, Pitch = 3 };
    static constexpr uint8_t  kNone        = 0xFF;
    static constexpr unsigned kReplyTicks  = 3;     // a reply this late is not coming
    static constexpr unsigned kMaxInflight = 8;     // chip requests allowed to be open

    static bool goesToChip(uint8_t kind) { return kind == Decode || kind == FeedAndPitch; }

    // Once at the top of every 20 ms tick.
    void beginTick() { if (sinceSend_ < 1000) ++sinceSend_; }

    // A frame was taken from the queue. Returns true if it must be sent to
    // the chip now.
    bool onDequeued(uint8_t kind)
    {
        if (kind != Silence && kind != FeedAndPitch && kind != Pitch) kind = Decode;
        order_.push_back(kind);
        if (!goesToChip(kind)) return false;
        sinceSend_ = 0;
        ++open_;
        while (open_ > kMaxInflight) dropOldestOpen();   // never let missed replies pile up
        return true;
    }

    // The chip delivered one reply. Returns Decode or FeedAndPitch. A reply
    // nobody is waiting for counts as Decode (it is played).
    uint8_t onReply()
    {
        if (order_.empty() || !goesToChip(order_.front())) return Decode;
        const uint8_t k = order_.front();
        order_.pop_front();
        --open_;
        return k;
    }

    // The next fill whose turn has come: Silence, Pitch, or kNone when there
    // is none (call again until kNone).
    uint8_t nextFill()
    {
        if (!order_.empty() && goesToChip(order_.front()) && sinceSend_ >= kReplyTicks) {
            while (!order_.empty() && goesToChip(order_.front())) {   // those replies are not coming
                order_.pop_front();
                --open_;
                ++lostReplies_;
            }
        }
        if (order_.empty() || goesToChip(order_.front())) return kNone;
        const uint8_t k = order_.front();
        order_.pop_front();
        return k;
    }

    unsigned openRequests() const { return open_; }
    unsigned pending() const      { return static_cast<unsigned>(order_.size()); }
    unsigned lostReplies() const  { return lostReplies_; }

    void reset()
    {
        order_.clear();
        open_ = 0;
        sinceSend_ = 1000;
    }

private:
    void dropOldestOpen()
    {
        for (auto it = order_.begin(); it != order_.end(); ++it) {
            if (goesToChip(*it)) { order_.erase(it); --open_; ++lostReplies_; return; }
        }
        open_ = 0;
    }

    std::deque<uint8_t> order_;          // kinds taken and not yet played, oldest first
    unsigned open_ = 0;                  // chip requests among them
    unsigned sinceSend_ = 1000;          // ticks since the last chip request
    unsigned lostReplies_ = 0;
};

} // namespace PiDroid
