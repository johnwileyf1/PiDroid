// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/vocoder/AMBEEngine.h
#pragma once

#include <cstdint>
#include <vector>
#include <mutex>
#include <atomic>
#include <string>
#include <memory>

#include "vocoder/AMBEHardwareModule.h"
#include "vocoder/AMBEFramer.h"
#include "vocoder/VocoderProfile.h"

namespace PiDroid {

class AMBEEngine {
public:
    explicit AMBEEngine(const std::string& devicePath);
    ~AMBEEngine();

    // Select the mode settings (init packets, frame sizes). Default is YSF.
    // Must be called before open(); ignored once the engine is open.
    void setProfile(const VocoderProfile& profile);
    const VocoderProfile& profile() const { return *profile_; }

    bool open();
    void close();
    bool isOpen() const;

    // ---------------------------------------------------------------------------
    // flushStale — drain any bytes sitting in the chip's output pipe.
    // Call once at the start of each RX session (before the first decode
    // request) to guarantee request/response alignment on the serial port.
    // ---------------------------------------------------------------------------
    void flushStale();

    // ---------------------------------------------------------------------------
    // Synchronous encode — TX capture thread.
    // Sends 160 PCM samples, blocks ~24ms for 6-byte AMBE response.
    // Holds ioMutex_ for the entire write + read cycle.
    // ---------------------------------------------------------------------------
    bool encode(const int16_t* pcm,
                std::size_t samples,
                std::vector<uint8_t>& outFrame);

    // ---------------------------------------------------------------------------
    // Async decode — two-phase split, active RX path.
    //
    // Phase 1: decodeAsync(ambe, len)
    //   Sends 13-byte request to DVStick, returns immediately.
    //
    // Phase 2: getAudio(pcmOut, samplesOut)
    //   Non-blocking poll. Returns true + 160 samples when ready.
    // ---------------------------------------------------------------------------
    bool decodeAsync(const uint8_t* ambe, std::size_t len);
    bool getAudio(int16_t* pcmOut, std::size_t& samplesOut);

private:
    std::string devicePath_;
    const VocoderProfile* profile_ = &ysfProfile();

    std::unique_ptr<AMBEHardwareModule> hw_;

    std::atomic<bool> open_{false};
    std::mutex        stateMutex_;
    std::mutex        ioMutex_;

    AMBEFramer framer_;

    void sendRaw(const uint8_t* data, std::size_t len);
    void drain();

    void logTx(const uint8_t* buf, std::size_t len);
    void logRx(const uint8_t* buf, std::size_t n);
};

} // namespace PiDroid
