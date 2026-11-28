// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/vocoder/DVStick30Enumerator.cpp
#include "vocoder/DVStick30Enumerator.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

/*
 * DVStick30Enumerator.cpp
 *
 * Recognition (in order):
 *  1. USB idVendor/idProduct read from sysfs by walking up from
 *     /sys/class/tty/<node>/device to the USB device. Must be 0403:6015.
 *  2. Only if the IDs cannot be read: DRIVER=ftdi_sio or PRODUCT=403/6015
 *     in the usual uevent files (the method confirmed on Pi 500).
 */

namespace PiDroid {

bool DVStick30Enumerator::IsAccessible(const std::string& path)
{
    struct stat st {};
    if (stat(path.c_str(), &st) != 0)
        return false;
    return (access(path.c_str(), R_OK | W_OK) == 0);
}

static std::string readFile(const std::string& path)
{
    std::ifstream f(path);
    if (!f.is_open())
        return {};
    std::string s, line;
    while (std::getline(f, line)) {
        if (!s.empty()) s += "\n";
        s += line;
    }
    return s;
}

static std::string cleanId(std::string s)
{
    s.erase(std::remove_if(s.begin(), s.end(),
            [](unsigned char c) { return std::isspace(c) != 0; }), s.end());
    std::transform(s.begin(), s.end(), s.begin(),
            [](unsigned char c) { return std::tolower(c); });
    return s;
}

// Walk up from the tty's sysfs device to the USB device that owns it.
static bool readUsbIds(const std::string& base, std::string& vid, std::string& pid)
{
    char buf[PATH_MAX];
    const std::string start = "/sys/class/tty/" + base + "/device";
    if (!realpath(start.c_str(), buf))
        return false;

    std::string dir = buf;
    for (int depth = 0; depth < 6 && dir.size() > 1; ++depth) {
        std::string v = cleanId(readFile(dir + "/idVendor"));
        std::string p = cleanId(readFile(dir + "/idProduct"));
        if (!v.empty() && !p.empty()) {
            vid = v;
            pid = p;
            return true;
        }
        const std::size_t pos = dir.find_last_of('/');
        if (pos == std::string::npos || pos == 0)
            break;
        dir.resize(pos);
    }
    return false;
}

static bool IsDVStick30(const std::string& devNode, std::string* how)
{
    std::string base = devNode.substr(devNode.find_last_of('/') + 1);

    // 1. USB vendor/product ID (authoritative)
    std::string vid, pid;
    if (readUsbIds(base, vid, pid)) {
        const bool ok = (vid == "0403" && pid == "6015");
        if (ok && how)
            *how = "USB ID 0403:6015";
        return ok;
    }

    // 2. IDs unreadable: fall back to uevent hints
    std::array<std::string, 4> ueventPaths = {
        "/sys/bus/usb-serial/devices/" + base + "/uevent",
        "/sys/bus/usb-serial/devices/" + base + "/device/uevent",
        "/sys/class/tty/" + base + "/device/uevent",
        "/sys/bus/usb/devices/" + base + "/uevent"
    };

    for (const auto& p : ueventPaths) {
        std::string content = readFile(p);
        if (content.empty())
            continue;

        const bool hit =
            content.find("DRIVER=ftdi_sio") != std::string::npos ||
            (content.find("PRODUCT=") != std::string::npos &&
             (content.find("403/6015") != std::string::npos ||
              content.find("0403/6015") != std::string::npos)) ||
            (content.find("ID_VENDOR_ID=0403") != std::string::npos &&
             content.find("ID_MODEL_ID=6015") != std::string::npos);
        if (hit) {
            if (how)
                *how = "FTDI driver (USB ID not readable)";
            return true;
        }
    }
    return false;
}

static bool nodeExists(const std::string& path)
{
    struct stat st {};
    return stat(path.c_str(), &st) == 0;
}

DVStick30Enumerator::Result DVStick30Enumerator::Locate()
{
    Result r;

    // 1. Environment override (used only if it can actually be opened)
    if (const char* env = std::getenv("PIDROID_AMBE_DEVICE")) {
        std::string candidate(env);
        if (!candidate.empty() && IsAccessible(candidate)) {
            r.status = Status::Found;
            r.path   = candidate;
            r.how    = "PIDROID_AMBE_DEVICE";
            return r;
        }
    }

    // 2. Scan ttyUSB0-9, then ttyACM0-9
    std::string denied;
    for (const char* prefix : { "/dev/ttyUSB", "/dev/ttyACM" }) {
        for (int i = 0; i < 10; ++i) {
            const std::string dev = std::string(prefix) + std::to_string(i);
            if (!nodeExists(dev))
                continue;
            std::string how;
            if (!IsDVStick30(dev, &how))
                continue;
            if (IsAccessible(dev)) {
                r.status = Status::Found;
                r.path   = dev;
                r.how    = how;
                return r;
            }
            if (denied.empty())
                denied = dev;
        }
    }

    if (!denied.empty()) {
        r.status = Status::PermissionDenied;
        r.path   = denied;
    }
    return r;
}

std::vector<std::string> DVStick30Enumerator::availablePorts()
{
    std::vector<std::string> ports;

    if (const char* env = std::getenv("PIDROID_AMBE_DEVICE")) {
        std::string candidate(env);
        if (!candidate.empty() && IsAccessible(candidate)) {
            ports.push_back(candidate);
            return ports;
        }
    }

    for (const char* prefix : { "/dev/ttyUSB", "/dev/ttyACM" }) {
        for (int i = 0; i < 10; ++i) {
            const std::string dev = std::string(prefix) + std::to_string(i);
            if (IsAccessible(dev) && IsDVStick30(dev, nullptr))
                ports.push_back(dev);
        }
    }
    return ports;
}

} // namespace PiDroid
