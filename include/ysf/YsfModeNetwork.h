// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/ysf/YsfModeNetwork.h
//
// YsfModeNetwork -- the YSF implementation of ModeNetwork. It owns a
// YSFNetwork unchanged and passes calls and signals straight through, so the
// YSF behaviour is exactly what it was before the mode refactor.

#pragma once

#include "core/ModeNetwork.h"
#include "ysf/YSFNetwork.h"

namespace PiDroid {

class YsfModeNetwork : public ModeNetwork
{
    Q_OBJECT

public:
    explicit YsfModeNetwork(QObject* parent = nullptr);
    ~YsfModeNetwork() override = default;

    void start(const QString& host,
               quint16        port,
               const QString& callsign) override;
    void stop() override;
    void sendFrame(const QByteArray& frame) override;

private:
    YSFNetwork ysf_;
};

} // namespace PiDroid
