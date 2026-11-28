// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
#include <QString>
#include <QtGlobal>

namespace PiDroid {

class AppConfig {
public:
    static AppConfig& instance();

    void load();
    void save();

    // Connection getters
    QString callsign() const { return m_callsign; }
    QString host()     const { return m_host; }
    quint16 port()     const { return m_port; }

    // Connection setters
    void setCallsign(const QString& v) { m_callsign = v.toUpper().trimmed(); }
    void setHost    (const QString& v) { m_host     = v.trimmed(); }
    void setPort    (quint16        v) { m_port     = v; }

    // Getters - Audio
    QString audioInputDevice()  const { return m_audioInput; }
    QString audioOutputDevice() const { return m_audioOutput; }
    int     inputVolume()       const { return m_inputVolume; }
    int     outputVolume()      const { return m_outputVolume; }
    bool    useAlc()            const { return m_useAlc; }

    // Getters - YSF
    bool    enableAtStart()     const { return m_enableAtStart; }
    QString defaultHost()       const { return m_defaultHost; }
    quint16 defaultPort()       const { return m_defaultPort; }

    // Setters - Audio
    void setAudioInputDevice (const QString& v) { m_audioInput   = v.trimmed(); }
    void setAudioOutputDevice(const QString& v) { m_audioOutput  = v.trimmed(); }
    void setInputVolume       (int v)           { m_inputVolume  = qBound(0, v, 100); }
    void setOutputVolume      (int v)           { m_outputVolume = qBound(0, v, 100); }
    void setUseAlc            (bool v)          { m_useAlc       = v; }

    // Setters - YSF
    void setEnableAtStart     (bool v)           { m_enableAtStart = v; }
    void setDefaultHost       (const QString& v) { m_defaultHost   = v.trimmed(); }
    void setDefaultPort       (quint16 v)        { m_defaultPort   = v; }

private:
    AppConfig();

    // Connection
    QString m_callsign = "";
    QString m_host     = "74.118.151.43";
    quint16 m_port     = 42000;

    // Audio
    QString m_audioInput   = "";
    QString m_audioOutput  = "";
    int     m_inputVolume  = 80;
    int     m_outputVolume = 80;
    bool    m_useAlc       = true;

    // YSF
    bool    m_enableAtStart  = false;
    QString m_defaultHost    = "";
    quint16 m_defaultPort    = 42000;
};

} // namespace PiDroid
