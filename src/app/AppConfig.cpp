// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "app/AppConfig.h"
#include "app/PiPaths.h"
#include "utils/LogMacros.h"
#include <QSettings>
#include <QDir>
#include <QFile>

namespace PiDroid {

// INI keys - Connection
static const char* KEY_CALLSIGN = "Connection/callsign";
static const char* KEY_HOST     = "Connection/host";
static const char* KEY_PORT     = "Connection/port";

// INI keys - Audio
static const char* KEY_AUDIO_IN     = "Audio/inputDevice";
static const char* KEY_AUDIO_OUT    = "Audio/outputDevice";
static const char* KEY_INPUT_VOL    = "Audio/inputVolume";
static const char* KEY_OUTPUT_VOL   = "Audio/outputVolume";
static const char* KEY_USE_ALC      = "Audio/useAlc";

// INI keys - YSF
static const char* KEY_ENABLE_START = "YSF/enableAtStart";
static const char* KEY_DEFAULT_HOST = "YSF/defaultHost";
static const char* KEY_DEFAULT_PORT = "YSF/defaultPort";

// INI keys - Mode and DMR
static const char* KEY_MODE         = "mode";   // top level = [General] mode=
static const char* KEY_START_MODE   = "startMode";  // ask | ysf | dmr
static const char* KEY_DMR_ID       = "DMR/id";
static const char* KEY_DMR_PASSWORD = "DMR/password";
static const char* KEY_DMR_TG       = "DMR/talkgroup";
static const char* KEY_DMR_HOST     = "DMR/host";
static const char* KEY_DMR_PORT     = "DMR/port";
static const char* KEY_DMR_RXGAIN   = "DMR/rxGainDb";
static const char* KEY_DMR_RXBUF    = "DMR/rxBufferMs";
static const char* KEY_DMR_LOOKUP   = "DMR/lookup";
static const char* KEY_DMR_CONNECT  = "DMR/connectAtStart";

// Owner read/write only. Applied before and after the password is written.
static void makeOwnerOnly(const QString& path) {
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

AppConfig& AppConfig::instance() {
    static AppConfig inst;
    return inst;
}

AppConfig::AppConfig() {}

void AppConfig::load() {
    // INI file location
    QSettings s(PiPaths::iniFile(), QSettings::IniFormat);

    // Connection
    m_callsign = s.value(KEY_CALLSIGN, m_callsign).toString();
    m_host     = s.value(KEY_HOST,     m_host).toString();
    m_port     = static_cast<quint16>(s.value(KEY_PORT, m_port).toUInt());

    // Audio
    m_audioInput   = s.value(KEY_AUDIO_IN,   m_audioInput).toString();
    m_audioOutput  = s.value(KEY_AUDIO_OUT,  m_audioOutput).toString();
    m_inputVolume  = s.value(KEY_INPUT_VOL,  m_inputVolume).toInt();
    m_outputVolume = s.value(KEY_OUTPUT_VOL, m_outputVolume).toInt();
    m_useAlc       = s.value(KEY_USE_ALC,    m_useAlc).toBool();

    // YSF
    m_enableAtStart = s.value(KEY_ENABLE_START, m_enableAtStart).toBool();
    m_defaultHost   = s.value(KEY_DEFAULT_HOST, m_defaultHost).toString();
    m_defaultPort   = static_cast<quint16>(s.value(KEY_DEFAULT_PORT, m_defaultPort).toUInt());

    // Mode and DMR
    m_mode = s.value(KEY_MODE, "ysf").toString().trimmed().toLower() == "dmr"
                 ? Mode::Dmr : Mode::Ysf;
    {
        const QString sm = s.value(KEY_START_MODE, "ask").toString().trimmed().toLower();
        m_startMode = sm == "ysf" ? StartMode::Ysf
                    : sm == "dmr" ? StartMode::Dmr : StartMode::Ask;
    }
    setDmrId       (s.value(KEY_DMR_ID,   m_dmrId).toUInt());
    setDmrTalkgroup(s.value(KEY_DMR_TG,   m_dmrTalkgroup).toUInt());
    m_dmrHost = s.value(KEY_DMR_HOST, m_dmrHost).toString().trimmed();
    m_dmrPort = static_cast<quint16>(s.value(KEY_DMR_PORT, m_dmrPort).toUInt());
    setDmrRxGainDb(s.value(KEY_DMR_RXGAIN, m_dmrRxGainDb).toInt());
    setDmrRxBufferMs(s.value(KEY_DMR_RXBUF, m_dmrRxBufferMs).toInt());
    m_dmrLookup = s.value(KEY_DMR_LOOKUP, m_dmrLookup).toBool();
    m_dmrConnectAtStart = s.value(KEY_DMR_CONNECT, m_dmrConnectAtStart).toBool();
    m_dmrPassword = s.value(KEY_DMR_PASSWORD, m_dmrPassword).toString();

    LOG_INFO("AppConfig", "loaded -- callsign=" + m_callsign.toStdString() +
                 " host=" + m_host.toStdString() + ":" + std::to_string(m_port) +
                 " mode=" + modeName().toStdString());
}

void AppConfig::save() {
    // When the file will hold the DMR password, make sure it exists and is
    // owner-only before the password is written into it.
    const bool hasPw = !m_dmrPassword.isEmpty();
    if (hasPw) {
        QDir().mkpath(PiPaths::configRoot());
        if (!QFile::exists(PiPaths::iniFile())) {
            QFile f(PiPaths::iniFile());
            if (f.open(QIODevice::WriteOnly))
                f.close();
        }
        makeOwnerOnly(PiPaths::iniFile());
    }

    // INI file location
    QSettings s(PiPaths::iniFile(), QSettings::IniFormat);

    // Connection
    s.setValue(KEY_CALLSIGN, m_callsign);
    s.setValue(KEY_HOST,     m_host);
    s.setValue(KEY_PORT,     m_port);

    // Audio
    s.setValue(KEY_AUDIO_IN,   m_audioInput);
    s.setValue(KEY_AUDIO_OUT,  m_audioOutput);
    s.setValue(KEY_INPUT_VOL,  m_inputVolume);
    s.setValue(KEY_OUTPUT_VOL, m_outputVolume);
    s.setValue(KEY_USE_ALC,    m_useAlc);

    // YSF
    s.setValue(KEY_ENABLE_START, m_enableAtStart);
    s.setValue(KEY_DEFAULT_HOST, m_defaultHost);
    s.setValue(KEY_DEFAULT_PORT, m_defaultPort);

    // Mode and DMR
    s.setValue(KEY_MODE,    modeName());
    s.setValue(KEY_START_MODE, startModeName());
    s.setValue(KEY_DMR_ID,  m_dmrId);
    s.setValue(KEY_DMR_TG,  m_dmrTalkgroup);
    s.setValue(KEY_DMR_HOST, m_dmrHost);
    s.setValue(KEY_DMR_PORT, m_dmrPort);
    s.setValue(KEY_DMR_RXGAIN, m_dmrRxGainDb);
    s.setValue(KEY_DMR_RXBUF, m_dmrRxBufferMs);
    s.setValue(KEY_DMR_LOOKUP, m_dmrLookup);
    s.setValue(KEY_DMR_CONNECT, m_dmrConnectAtStart);
    if (hasPw)
        s.setValue(KEY_DMR_PASSWORD, m_dmrPassword);
    else
        s.remove(KEY_DMR_PASSWORD);     // a cleared password leaves the file

    s.sync();

    if (hasPw)
        makeOwnerOnly(PiPaths::iniFile());  // the write may have replaced the file

    LOG_INFO("AppConfig", "saved -- callsign=" + m_callsign.toStdString() +
                 " host=" + m_host.toStdString() + ":" + std::to_string(m_port) +
                 " mode=" + modeName().toStdString());
}

} // namespace PiDroid
