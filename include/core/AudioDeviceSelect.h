// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
// include/core/AudioDeviceSelect.h
//
// Shared by RxSession (output) and TxSession (input). Picks the configured
// audio device, or the system default when none is configured or the
// configured one is not present. Header-only.

#include <QAudio>
#include <QAudioDeviceInfo>
#include <QList>
#include <QString>

namespace PiDroid {

struct AudioPick
{
    QAudioDeviceInfo device;               // null if the system has no device
    bool             usingDefault = true;
    bool             fellBack     = false;  // configured name was not found
    QString          note;                  // dashboard text when fellBack
};

inline AudioPick pickAudioDevice(QAudio::Mode mode, const QString& wanted)
{
    AudioPick r;
    r.device = (mode == QAudio::AudioOutput)
                   ? QAudioDeviceInfo::defaultOutputDevice()
                   : QAudioDeviceInfo::defaultInputDevice();
    if (wanted.isEmpty())
        return r;

    const QList<QAudioDeviceInfo> all = QAudioDeviceInfo::availableDevices(mode);
    for (const QAudioDeviceInfo& d : all) {
        if (d.deviceName() == wanted) {
            r.device       = d;
            r.usingDefault = false;
            return r;
        }
    }
    r.fellBack = true;
    r.note = QString("%1 \"%2\" not found - using system default")
                 .arg(QString(mode == QAudio::AudioOutput ? "Audio output"
                                                          : "Microphone"),
                      wanted);
    return r;
}

} // namespace PiDroid
