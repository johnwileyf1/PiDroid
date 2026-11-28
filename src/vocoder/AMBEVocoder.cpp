// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/vocoder/AMBEVocoder.cpp

#include "vocoder/AMBEVocoder.h"
#include "vocoder/DVStick30Enumerator.h"
#include "utils/Logger.h"
#include "utils/LogMacros.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

namespace PiDroid {

static constexpr std::size_t AMBE_PCM_SAMPLES = 160;
// The AMBE channel payload length returned by the stick can vary.
// Return 0 to indicate variable/unknown encoded size.
static constexpr std::size_t AMBE_FRAME_BYTES = 0;

AMBEVocoder::AMBEVocoder()
{
    // Use the enumerator to find the DVStick30 automatically.
    // Checks PIDROID_AMBE_DEVICE env var first, then scans
    // /dev/ttyUSB* and /dev/ttyACM* for FTDI FT230X (0403:6015).
    // Found by USB ID 0403:6015. If it is not usable we do NOT guess a
    // port: opening some other serial device would send it DVSI commands.
    const auto found = DVStick30Enumerator::Locate();
    if (found.status == DVStick30Enumerator::Status::Found) {
        devicePath_ = found.path;
        LOG_INFO("AMBEVocoder",
                 "DVStick30 found at " + devicePath_ + " (" + found.how + ")");
    } else {
        lastError_ = describeFailure();
        LOG_ERROR("AMBEVocoder", lastError_);
    }

    engine_ = std::make_unique<AMBEEngine>(devicePath_);
}

AMBEVocoder::~AMBEVocoder()
{
    close();
}

bool AMBEVocoder::open()
{
    if (!engine_)
        return false;

    if (engine_->open()) {
        lastError_.clear();
        return true;
    }
    lastError_ = describeFailure();
    LOG_ERROR("AMBEVocoder", lastError_);
    return false;
}

std::string AMBEVocoder::describeFailure() const
{
    using E = DVStick30Enumerator;
    const std::string fix =
        "run: sudo usermod -aG dialout $USER  then log out and back in";

    if (devicePath_.empty()) {
        const auto r = E::Locate();
        if (r.status == E::Status::PermissionDenied)
            return "DVStick30 found at " + r.path +
                   " but you do not have permission to use it - " + fix;
        if (r.status == E::Status::Found)
            return "DVStick30 is now available at " + r.path +
                   ". Restart PiDroid to use it.";
        return "DVStick30 not found. Plug it into a USB port, "
               "then restart PiDroid.";
    }

    errno = 0;
    int fd = ::open(devicePath_.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    const int e = errno;
    if (fd >= 0) {
        ::close(fd);
        return "DVStick30 at " + devicePath_ + " did not start. "
               "Unplug it, plug it back in, then restart PiDroid.";
    }
    if (e == EACCES || e == EPERM)
        return "No permission to use the DVStick30 at " + devicePath_ +
               " - " + fix;
    if (e == EBUSY)
        return "DVStick30 at " + devicePath_ + " is in use by another "
               "program (on Ubuntu often ModemManager). Close it, or run: "
               "sudo systemctl stop ModemManager  then restart PiDroid.";
    if (e == ENOENT || e == ENODEV || e == EIO)
        return "DVStick30 at " + devicePath_ + " was unplugged. "
               "Plug it back in, then restart PiDroid.";
    return "Cannot open DVStick30 at " + devicePath_ + ": " + std::strerror(e);
}

void AMBEVocoder::close()
{
    if (engine_)
        engine_->close();
}

bool AMBEVocoder::isOpen() const
{
    return engine_ && engine_->isOpen();
}

// ------------------------------------------------------------
// Encode (TX path)
// ------------------------------------------------------------

bool AMBEVocoder::encode(const int16_t* pcm,
                         std::size_t    samples,
                         std::vector<uint8_t>& outFrame)
{
    if (!engine_ || !engine_->isOpen()) {
        LOG_WARN("AMBEVocoder", "encode failed: engine not open");
        return false;
    }

    bool ok = engine_->encode(pcm, samples, outFrame);
    if (!ok)
        LOG_WARN("AMBEVocoder", "encode failed: engine returned false");

    return ok;
}

} // namespace PiDroid
