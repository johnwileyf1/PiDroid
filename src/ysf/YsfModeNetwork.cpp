// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/ysf/YsfModeNetwork.cpp

#include "ysf/YsfModeNetwork.h"

namespace PiDroid {

YsfModeNetwork::YsfModeNetwork(QObject* parent)
    : ModeNetwork(parent)
    , ysf_(this)
{
    // Signal-to-signal relays: every YSFNetwork signal is re-emitted, with
    // the same arguments, as the matching ModeNetwork signal.
    connect(&ysf_, &YSFNetwork::streamStarted,
            this,  &ModeNetwork::streamStarted);
    connect(&ysf_, &YSFNetwork::streamEnded,
            this,  &ModeNetwork::streamEnded);
    connect(&ysf_, &YSFNetwork::ambeFrameReceived,
            this,  &ModeNetwork::ambeFrameReceived);
    connect(&ysf_, &YSFNetwork::callInfoUpdated,
            this,  &ModeNetwork::callInfoUpdated);
    connect(&ysf_, &YSFNetwork::connectionInfo,
            this,  &ModeNetwork::connectionInfo);
    connect(&ysf_, &YSFNetwork::connectionHealthChanged,
            this,  &ModeNetwork::connectionHealthChanged);
}

void YsfModeNetwork::start(const QString& host,
                           quint16        port,
                           const QString& callsign)
{
    ysf_.start(host, port, callsign);
}

void YsfModeNetwork::stop()
{
    ysf_.stop();
}

void YsfModeNetwork::sendFrame(const QByteArray& frame)
{
    ysf_.sendFrame(frame);
}

} // namespace PiDroid
