// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "app/AppConfig.h"
#include "utils/LogMacros.h"
#include <QSettings>
#include <QDir>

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

AppConfig& AppConfig::instance() {
    static AppConfig inst;
    return inst;
}

AppConfig::AppConfig() {}

void AppConfig::load() {
    // INI file location
    QSettings s(QDir::homePath() + "/.config/pidroid.ini", QSettings::IniFormat);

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

    LOG_INFO("AppConfig", "loaded -- callsign=" + m_callsign.toStdString() +
                 " host=" + m_host.toStdString() + ":" + std::to_string(m_port));
}

void AppConfig::save() {
    // INI file location
    QSettings s(QDir::homePath() + "/.config/pidroid.ini", QSettings::IniFormat);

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

    s.sync();

    LOG_INFO("AppConfig", "saved -- callsign=" + m_callsign.toStdString() +
                 " host=" + m_host.toStdString() + ":" + std::to_string(m_port));
}

} // namespace PiDroid
