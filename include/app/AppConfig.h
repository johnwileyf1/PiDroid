// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
#include <QString>
#include <QtGlobal>

namespace PiDroid {

// The voice mode in use. It can change while the program runs: the pipeline
// reads it each time you link, and re-initializes the vocoder if it changed.
enum class Mode { Ysf, Dmr };

// What the program does at start: ask which mode to use, or go straight to
// one. (The "mode" setting itself always holds the mode last used.)
enum class StartMode { Ask, Ysf, Dmr };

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

    // Mode
    Mode    mode()     const { return m_mode; }
    QString modeName() const { return m_mode == Mode::Dmr ? "dmr" : "ysf"; }
    void    setMode(Mode v)  { m_mode = v; }

    // Start-up behaviour: ask, or start in a fixed mode.
    StartMode startMode()     const { return m_startMode; }
    QString   startModeName() const {
        return m_startMode == StartMode::Ysf ? "ysf"
             : m_startMode == StartMode::Dmr ? "dmr" : "ask";
    }
    void      setStartMode(StartMode v) { m_startMode = v; }
    // The mode to begin in for a given start-up setting and last-used mode.
    static Mode modeForStart(StartMode s, Mode lastUsed) {
        return s == StartMode::Ysf ? Mode::Ysf
             : s == StartMode::Dmr ? Mode::Dmr : lastUsed;
    }

    // Getters - DMR (BrandMeister, Rewind terminal protocol)
    quint32 dmrId()         const { return m_dmrId; }
    QString dmrPassword()   const { return m_dmrPassword; }
    quint32 dmrTalkgroup()  const { return m_dmrTalkgroup; }
    QString dmrHost()       const { return m_dmrHost; }
    quint16 dmrPort()       const { return m_dmrPort; }
    int     dmrRxGainDb()   const { return m_dmrRxGainDb; }
    int     dmrRxBufferMs() const { return m_dmrRxBufferMs; }
    // Look up the callsign and name behind each heard DMR ID on RadioID.net.
    bool    dmrLookup()     const { return m_dmrLookup; }

    // Setters - DMR. IDs and talkgroups are 24-bit numbers (0 = not set).
    void setDmrId        (quint32 v)        { m_dmrId        = v > 0xFFFFFFu ? 0 : v; }
    void setDmrPassword  (const QString& v) { m_dmrPassword  = v; }
    void setDmrTalkgroup (quint32 v)        { m_dmrTalkgroup = v > 0xFFFFFFu ? 0 : v; }
    void setDmrHost      (const QString& v) { m_dmrHost      = v.trimmed(); }
    void setDmrPort      (quint16 v)        { m_dmrPort      = v; }
    // Software volume added to received DMR audio, -12 to +24 dB. DMR audio
    // comes off the DVStick30 quieter than YSF.
    void setDmrRxGainDb  (int v)            { m_dmrRxGainDb  = qBound(-12, v, 24); }
    // Audio queued before a DMR call starts playing, 150 to 600 ms. A larger
    // cushion hides bursty internet arrival, at the cost of a later start.
    void setDmrRxBufferMs(int v)            { m_dmrRxBufferMs = qBound(150, v, 600); }
    void setDmrLookup    (bool v)           { m_dmrLookup    = v; }

    // Log in to the DMR master as soon as PiDroid starts in DMR mode (off
    // until the user turns it on; needs the DMR ID and password to be set).
    bool    dmrConnectAtStart() const { return m_dmrConnectAtStart; }
    void    setDmrConnectAtStart(bool v) { m_dmrConnectAtStart = v; }

    // True until the user has entered a callsign: the first run of a new
    // install. The main window opens Settings for them.
    bool needsFirstRunSetup() const { return m_callsign.trimmed().isEmpty(); }

    // The DMR password is kept in the settings file (pidroid.ini) in plain
    // text, and the file is made readable by its owner only whenever a
    // password is written. It is never logged.

private:
    AppConfig();

    // Connection
    QString m_callsign = "";
    QString m_host     = "";               // a new user chooses their own reflector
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

    // Mode and DMR
    Mode    m_mode         = Mode::Ysf;
    StartMode m_startMode  = StartMode::Ask;
    quint32 m_dmrId        = 0;
    QString m_dmrPassword  = "";
    quint32 m_dmrTalkgroup = 0;
    QString m_dmrHost      = "3102.master.brandmeister.network";
    quint16 m_dmrPort      = 54006;
    int     m_dmrRxGainDb  = 6;
    int     m_dmrRxBufferMs = 350;
    bool    m_dmrLookup    = true;
    bool    m_dmrConnectAtStart = false;
};

} // namespace PiDroid
