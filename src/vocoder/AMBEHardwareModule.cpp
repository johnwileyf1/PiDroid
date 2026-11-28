// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/vocoder/AMBEHardwareModule.cpp
#include "vocoder/AMBEHardwareModule.h"
#include <QMutexLocker>
#include <QDebug>
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <cstring>

namespace PiDroid {

// ---------------------------------------------------------------------------
// Constructor / Destructor
// ---------------------------------------------------------------------------

AMBEHardwareModule::AMBEHardwareModule(const std::string& devicePath,
                                       QObject* parent)
    : QObject(parent),
      devicePath_(devicePath),
      fd_(-1)
{
    openInternal();
}

AMBEHardwareModule::~AMBEHardwareModule()
{
    closeInternal();
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

bool AMBEHardwareModule::isOpen() const
{
    return fd_ >= 0;
}

bool AMBEHardwareModule::writeBytes(const uint8_t* data, std::size_t len)
{
    QMutexLocker lock(&mutex_);
    if (fd_ < 0) return false;
    std::size_t total = 0;
    while (total < len)
    {
        ssize_t w = ::write(fd_, data + total, len - total);
        if (w < 0)
            return false;
        total += static_cast<std::size_t>(w);
    }
    // tcdrain() removed — it blocked for ~70ms per call on the Pi,
    // causing 100ms effective decode time instead of the expected 30ms.
    // The FTDI USB-serial adapter buffers and transmits reliably without
    // requiring explicit drain — the DVStick responds correctly.
    return true;
}

int AMBEHardwareModule::readBytes(uint8_t* buffer, std::size_t maxLen, int timeoutMs)
{
    QMutexLocker lock(&mutex_);
    if (fd_ < 0) return -1;
    struct pollfd pfd;
    pfd.fd = fd_;
    pfd.events = POLLIN;
    pfd.revents = 0;
    int pret = ::poll(&pfd, 1, timeoutMs);
    if (pret < 0)
        return -1;
    if (pret == 0)
        return 0;   // timeout
    if (!(pfd.revents & POLLIN))
        return 0;
    ssize_t r = ::read(fd_, buffer, maxLen);
    if (r < 0)
        return -1;
    return static_cast<int>(r);
}

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------

bool AMBEHardwareModule::openInternal()
{
    QMutexLocker lock(&mutex_);
    fd_ = ::open(devicePath_.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd_ < 0)
        return false;
    if (!configurePort(fd_))
    {
        ::close(fd_);
        fd_ = -1;
        return false;
    }
    // Assert RTS — DVStick30 requires RTS held high before it will respond.
    int flags = TIOCM_RTS;
    if (::ioctl(fd_, TIOCMBIS, &flags) < 0)
    {
        qDebug() << "[AMBEHardwareModule] WARNING: failed to assert RTS via ioctl";
        // Non-fatal — some USB-serial adapters handle this automatically.
    }
    return true;
}

void AMBEHardwareModule::closeInternal()
{
    QMutexLocker lock(&mutex_);
    if (fd_ >= 0)
    {
        // De-assert RTS on close
        int flags = TIOCM_RTS;
        ::ioctl(fd_, TIOCMBIC, &flags);
        ::close(fd_);
        fd_ = -1;
    }
}

bool AMBEHardwareModule::configurePort(int fd)
{
    struct termios tio;
    if (tcgetattr(fd, &tio) != 0)
        return false;
    cfmakeraw(&tio);
    // 460800 baud, 8N1
    cfsetispeed(&tio, B460800);
    cfsetospeed(&tio, B460800);
    tio.c_cflag &= ~CSIZE;
    tio.c_cflag |= CS8;
    tio.c_cflag &= ~PARENB;
    tio.c_cflag &= ~CSTOPB;
    // No software flow control
    tio.c_iflag &= ~(IXON | IXOFF | IXANY);
    // No hardware flow control in termios — RTS is asserted manually via ioctl
    tio.c_cflag &= ~CRTSCTS;
    tio.c_cflag |= CLOCAL | CREAD;
    // Non-blocking reads
    tio.c_cc[VMIN]  = 0;
    tio.c_cc[VTIME] = 0;   // non-blocking - poll() handles all timeouts
    if (tcsetattr(fd, TCSANOW, &tio) != 0)
        return false;
    // Flush any stale bytes from a previous session
    ::tcflush(fd, TCIOFLUSH);
    return true;
}

} // namespace PiDroid
