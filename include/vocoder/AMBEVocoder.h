// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <memory>
#include <string>

#include "vocoder/AMBEEngine.h"

namespace PiDroid {

class AMBEVocoder {
public:
    // Default constructor for PipelineController
    AMBEVocoder();

    ~AMBEVocoder();

    // Encode PCM -> DV frame (TX path)
    bool encode(const int16_t* pcm,
                std::size_t samples,
                std::vector<uint8_t>& outFrame);

    // Engine control
    bool open();
    void close();
    bool isOpen() const;

    // Plain-language reason the last open/detect failed (empty if OK).
    const std::string& lastError() const { return lastError_; }

    // Direct engine access for async decode path in RxSession.
    // Returns nullptr if engine has not been constructed yet.
    AMBEEngine* getEngine() const { return engine_.get(); }

private:
    std::unique_ptr<AMBEEngine> engine_;
    std::string devicePath_;
    std::string lastError_;

    std::string describeFailure() const;
};

} // namespace PiDroid
