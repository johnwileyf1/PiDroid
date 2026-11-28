// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/vocoder/AMBEHardwareModule.h
#pragma once

#include <QObject>
#include <QMutex>

#include <cstddef>
#include <cstdint>
#include <string>

namespace PiDroid {

/*
 * AMBEHardwareModule
 *
 * Thin, thread‑safe wrapper around the DVSI AMBE3000 USB serial device.
 * Responsibilities:
 *   - Open /dev/ttyUSBx at 460800 baud, 8N1
 *   - Provide blocking read with timeout
 *   - Provide thread‑safe write
 *
 * Notes on semantics:
 *  - writeBytes() is thread-safe and will attempt to write all bytes. It
 *    flushes the serial output (tcdrain or equivalent) so callers can rely
 *    on the data being transmitted before proceeding.
 *  - readBytes() implements a blocking read with a millisecond timeout and
 *    returns:
 *       >0 : number of bytes read
 *        0 : timeout with no data available
 *       <0 : error
 *    The implementation uses select()/read() (or VMIN/VTIME) to provide
 *    inter-byte and overall timeout behavior compatible with DVSI sticks.
 *
 * Higher‑level framing (0x61 ... DVSI commands) is handled by AMBEVocoder/AMBEFramer.
 */
class AMBEHardwareModule : public QObject
{
    Q_OBJECT

public:
    explicit AMBEHardwareModule(const std::string& devicePath,
                                QObject* parent = nullptr);
    ~AMBEHardwareModule() override;

    // True if the underlying serial device is open.
    bool isOpen() const;

    // Thread‑safe write of raw bytes to the device.
    // Returns true on success, false on error.
    // This call will block until all bytes are written and the driver
    // has transmitted them (flush/drain behavior).
    bool writeBytes(const uint8_t* data, std::size_t len);

    // Blocking read with timeout (in milliseconds).
    // Returns:
    //   >0 : number of bytes read
    //    0 : timeout with no data
    //   <0 : error
    // The timeout semantics are millisecond-granular and compatible with
    // DVSI inter-byte timing expectations.
    int readBytes(uint8_t* buffer, std::size_t maxLen, int timeoutMs);

private:
    bool openInternal();
    void closeInternal();
    bool configurePort(int fd);

private:
    std::string devicePath_;
    int         fd_ = -1;

    mutable QMutex mutex_;
};

} // namespace PiDroid
