// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

#include <string>
#include <vector>

/*
 * DVStick30Enumerator
 *
 * Locates a DVSI DVStick30 (FTDI FT230X, USB 0403:6015) on Linux.
 *
 * Search order:
 *   1. Environment variable PIDROID_AMBE_DEVICE
 *   2. /dev/ttyUSB0-9
 *   3. /dev/ttyACM0-9
 *
 * A node is accepted only if its USB vendor/product ID is 0403:6015.
 * The FTDI driver name is used only when the IDs cannot be read.
 * A matching stick the current user may not open is reported as
 * PermissionDenied rather than "not found".
 */

namespace PiDroid {

class DVStick30Enumerator
{
public:
    enum class Status { Found, NotPresent, PermissionDenied };

    struct Result {
        Status      status = Status::NotPresent;
        std::string path;   // device node (Found / PermissionDenied)
        std::string how;    // how it was recognised (for the log)
    };

    // Full diagnosis: where the stick is, and why not if it is not usable.
    static Result Locate();

    // Returns all usable DVStick device paths found on the system.
    static std::vector<std::string> availablePorts();

private:
    static bool IsAccessible(const std::string& path);
};

} // namespace PiDroid
