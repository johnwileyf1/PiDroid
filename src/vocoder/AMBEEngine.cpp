// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/vocoder/AMBEEngine.cpp
#include "vocoder/AMBEEngine.h"
#include "vocoder/AMBEFramer.h"
#include "utils/LogMacros.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <thread>
#include <mutex>

namespace PiDroid {

using namespace std::chrono_literals;

static constexpr std::size_t PCM_SAMPLES = 160;

// Encode response (PCM->AMBE) returns 6 AMBE bytes.
// Confirmed from log: payload = [01 01 31 CD 4A C3 01 B6 E6]
//   payload[0] = 0x01  type = CHANNEL
//   payload[1] = 0x01  field ID = CHAND
//   payload[2] = 0x31  mode/opcode
//   payload[3..8] = 6 AMBE bytes
// EncodeVD2Vch expects 7 bytes — the 7th is zero-padded, which is correct
// since bit 48 of the encoded frame is always 0 for this RATEP.
static constexpr std::size_t ENCODE_AMBE_SIZE = 6;

// Decode request sends 7 bytes to the chip (all 49 bits of the YSF DN
// AMBE frame). DecodeVD2Vch extracts 49 bits into 7 bytes; all 7 are
// passed to the chip for a complete decode.
static constexpr std::size_t DECODE_AMBE_SIZE = 7;

// ---------------------------------------------------------------------------
// DVSI / DVStick30 raw config frames
//   PKT_RESETSOFTCFG (0x33) — soft config reset
//   PKT_GAIN                — 61 00 03 00 4B EF 1E
//   PKT_RATEP               — YSF DN rate parameters
// ---------------------------------------------------------------------------

static const uint8_t AMBE3000_RESET[6] = {
    0x61, 0x00, 0x02, 0x00, 0x33, 0x31
};

static const uint8_t AMBE3000_GAIN[7] = {
    0x61, 0x00, 0x03, 0x00, 0x4B, 0xEF, 0x1E
};

static const uint8_t AMBE3000_RATEP_YSF[17] = {
    0x61, 0x00, 0x0D, 0x00, 0x0A,
    0x04, 0x31, 0x07, 0x54,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x70, 0x31
};

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static std::string hexDump(const uint8_t* data, std::size_t len)
{
    std::ostringstream ss;
    ss << std::hex << std::uppercase << std::setfill('0');
    for (std::size_t i = 0; i < len; ++i) {
        ss << std::setw(2) << int(data[i]);
        if (i + 1 < len) ss << ' ';
    }
    return ss.str();
}

// ---------------------------------------------------------------------------
// Constructor / Destructor
// ---------------------------------------------------------------------------

AMBEEngine::AMBEEngine(const std::string& devicePath)
    : devicePath_(devicePath),
      hw_(std::make_unique<AMBEHardwareModule>(devicePath_))
{
}

AMBEEngine::~AMBEEngine()
{
    close();
}

// ---------------------------------------------------------------------------
// Logging — only used during init/drain
// ---------------------------------------------------------------------------

void AMBEEngine::logTx(const uint8_t* buf, std::size_t len)
{
    std::ostringstream ss;
    ss << "TX (" << len << "): " << hexDump(buf, len);
    LOG_INFO("AMBEEngine", ss.str());
}

void AMBEEngine::logRx(const uint8_t* buf, std::size_t n)
{
    std::ostringstream ss;
    ss << "RX chunk (" << n << "): " << hexDump(buf, n);
    LOG_INFO("AMBEEngine", ss.str());
}

// ---------------------------------------------------------------------------
// sendRaw / drain
// ---------------------------------------------------------------------------

void AMBEEngine::sendRaw(const uint8_t* data, std::size_t len)
{
    if (!hw_ || !hw_->isOpen()) return;
    logTx(data, len);
    hw_->writeBytes(data, len);
}

void AMBEEngine::drain()
{
    uint8_t rxBuf[256];
    int n = 0;
    do {
        n = hw_->readBytes(rxBuf, sizeof(rxBuf), 50);
        if (n > 0)
            logRx(rxBuf, static_cast<std::size_t>(n));
    } while (n > 0);
    framer_.reset();
}

// ---------------------------------------------------------------------------
// open / close
// ---------------------------------------------------------------------------

bool AMBEEngine::open()
{
    std::lock_guard<std::mutex> lock(stateMutex_);

    if (open_) return true;
    if (!hw_ || !hw_->isOpen()) return false;

    framer_.reset();

    sendRaw(AMBE3000_RESET, sizeof(AMBE3000_RESET));
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    drain();

    sendRaw(AMBE3000_GAIN, sizeof(AMBE3000_GAIN));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    sendRaw(AMBE3000_RATEP_YSF, sizeof(AMBE3000_RATEP_YSF));
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    drain();

    open_ = true;
    LOG_INFO("AMBEEngine", "open: DVStick30 initialised successfully");
    return true;
}

void AMBEEngine::close()
{
    std::lock_guard<std::mutex> lock(stateMutex_);
    if (!open_) return;
    open_ = false;
    framer_.reset();
}

bool AMBEEngine::isOpen() const
{
    return open_;
}

// ---------------------------------------------------------------------------
// flushStale — drain any bytes the chip sent that were not consumed.
// Call at the start of each RX session before the first decode request.
// ---------------------------------------------------------------------------
void AMBEEngine::flushStale()
{
    std::lock_guard<std::mutex> lock(ioMutex_);

    uint8_t rxBuf[512];
    int total = 0;
    int n;

    do {
        n = hw_->readBytes(rxBuf, sizeof(rxBuf), 30);
        if (n > 0)
            total += n;
    } while (n > 0);

    framer_.reset();

    if (total > 0) {
        LOG_INFO("AMBEEngine",
                     "flushStale: discarded " + std::to_string(total) +
                     " stale bytes");
    } else {
        LOG_INFO("AMBEEngine", "flushStale: pipe clean");
    }
}

// ---------------------------------------------------------------------------
// encode — synchronous, TX capture thread.
//
// Sends 160 PCM samples, blocks until chip returns encoded AMBE.
//
// Encode response payload layout (confirmed from log):
//   payload[0] = 0x01  type = CHANNEL
//   payload[1] = 0x01  field ID = CHAND
//   payload[2] = 0x31  mode/opcode
//   payload[3..8] = 6 AMBE bytes  (ENCODE_AMBE_SIZE = 6)
//
// outFrame is sized to 7 bytes by the caller (EncodeVD2Vch needs 7).
// We copy 6 real bytes from payload[3..8]; the vector is zero-initialized
// so byte 6 is 0x00, which is correct — bit 48 is always 0 for this RATEP.
//
// Holds ioMutex_ for the entire write + read cycle.
// ---------------------------------------------------------------------------
bool AMBEEngine::encode(const int16_t* pcm,
                        std::size_t samples,
                        std::vector<uint8_t>& outFrame)
{
    outFrame.clear();

    if (!pcm || samples != PCM_SAMPLES) return false;
    if (!open_ || !hw_ || !hw_->isOpen()) return false;

    uint8_t packet[327];
    packet[0] = 0x61;
    packet[1] = 0x01;
    packet[2] = 0x43;
    packet[3] = 0x02;
    packet[4] = 0x40;
    packet[5] = 0x00;
    packet[6] = 0xA0;

    for (int i = 0; i < 160; ++i) {
        packet[(i * 2) + 7] = (pcm[i] >> 8) & 0xFF;
        packet[(i * 2) + 8] =  pcm[i]       & 0xFF;
    }

    std::lock_guard<std::mutex> lock(ioMutex_);
    hw_->writeBytes(packet, sizeof(packet));

    uint8_t rxBuf[512];
    auto start = std::chrono::steady_clock::now();

    for (;;) {
        if (!open_ || !hw_->isOpen()) return false;

        int n = hw_->readBytes(rxBuf, sizeof(rxBuf), 50);
        if (n > 0)
            framer_.feed(rxBuf, static_cast<std::size_t>(n));

        AMBEFrame f;
        if (framer_.popFrame(f)) {
            if (f.payload.size() >= 9 &&
                f.payload[0] == 0x01 &&
                f.payload[1] == 0x01)
            {
                // Extract 6 AMBE bytes from payload[3..8].
                // Pad to 7 bytes with a trailing 0x00 so EncodeVD2Vch
                // receives a full 7-byte buffer (bit 48 = 0).
                outFrame.assign(f.payload.begin() + 3,
                                f.payload.begin() + 3 + ENCODE_AMBE_SIZE);
                outFrame.push_back(0x00);  // byte 6 = bit 48 = 0
                return true;
            }
        }

        if (std::chrono::steady_clock::now() - start > 500ms)
            return false;
    }
}

// ---------------------------------------------------------------------------
// decodeAsync — Phase 1: send 7-byte AMBE to DVStick, return immediately.
// ---------------------------------------------------------------------------
bool AMBEEngine::decodeAsync(const uint8_t* ambe, std::size_t len)
{
    if (!ambe || len == 0) return false;
    if (!open_ || !hw_ || !hw_->isOpen()) return false;

    // 13-byte packet: 6 header + 7 AMBE bytes
    uint8_t packet[13];
    packet[0] = 0x61;
    packet[1] = 0x00;
    packet[2] = 0x09;
    packet[3] = 0x01;
    packet[4] = 0x01;
    packet[5] = 0x31;
    std::memcpy(packet + 6, ambe, std::min(len, DECODE_AMBE_SIZE));

    hw_->writeBytes(packet, sizeof(packet));
    return true;
}

// ---------------------------------------------------------------------------
// getAudio — Phase 2: non-blocking poll for PCM response.
// ---------------------------------------------------------------------------
bool AMBEEngine::getAudio(int16_t* pcmOut, std::size_t& samplesOut)
{
    samplesOut = 0;

    if (!pcmOut) return false;
    if (!open_ || !hw_ || !hw_->isOpen()) return false;

    uint8_t rxBuf[512];

    int n = hw_->readBytes(rxBuf, sizeof(rxBuf), 5);
    if (n > 0)
        framer_.feed(rxBuf, static_cast<std::size_t>(n));

    AMBEFrame f;
    if (!framer_.popFrame(f))
        return false;

    if (f.payload.size() >= 322 &&
        f.payload[0] == 0x02 &&
        f.payload[2] == 0xA0)
    {
        for (std::size_t i = 0; i < 160; ++i) {
            // Bounds-checked: a payload of exactly 322 bytes lacks the
            // last low byte; read it as 0 instead of past the end.
            const std::size_t plen = f.payload.size();
            uint8_t hi = (3 + 2 * i     < plen) ? f.payload[3 + 2 * i]     : 0;
            uint8_t lo = (3 + 2 * i + 1 < plen) ? f.payload[3 + 2 * i + 1] : 0;
            pcmOut[i]  = static_cast<int16_t>((hi << 8) | lo);
        }
        samplesOut = 160;

        return true;
    }

    static int badCount = 0;
    if (badCount < 5 && f.payload.size() >= 3) {
        std::ostringstream ss;
        ss << "getAudio: unexpected frame size=" << f.payload.size()
           << " payload[0..2]="
           << std::hex << std::uppercase
           << std::setw(2) << std::setfill('0') << int(f.payload[0]) << " "
           << std::setw(2) << std::setfill('0') << int(f.payload[1]) << " "
           << std::setw(2) << std::setfill('0') << int(f.payload[2]);
        LOG_WARN("AMBEEngine", ss.str());
        ++badCount;
    }

    return false;
}

} // namespace PiDroid
