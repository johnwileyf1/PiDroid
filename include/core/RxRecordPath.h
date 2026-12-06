// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/core/RxRecordPath.h
//
// Where receive recordings go (PIDROID_RX_RECORD=1): the folder "rxrec" inside
// the log folder (PiPaths::logDir(), in a dev run <tree>/logs), in files that
// start with rx_<date>_<time> of the program start. DmrNetwork adds ".pcap"
// (the packets the server sent, see core/RewindCapture.h); RxSession adds
// "_played.wav", "_chip.wav" and "_marks.txt" (see core/RxRecorder.h).
// Recordings hold other operators' voices: logs folder only, never the
// repository.

#pragma once

#include "app/PiPaths.h"

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QString>

namespace PiDroid {

// The path every recording file of this run starts with, or empty when
// recording is off or the folder cannot be made.
inline QString rxRecordBase()
{
    const QByteArray v = qgetenv("PIDROID_RX_RECORD");
    if (v.isEmpty() || v == "0")
        return QString();
    static const QString stamp =
        QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    const QString dir = PiPaths::logDir() + QStringLiteral("/rxrec");
    if (!QDir().mkpath(dir))
        return QString();
    return dir + QStringLiteral("/rx_") + stamp;
}

} // namespace PiDroid
