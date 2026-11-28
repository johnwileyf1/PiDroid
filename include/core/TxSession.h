// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
// include/core/TxSession.h
//
// TxSession -- owns the complete TX pipeline:
//   mic capture -> input pad -> ALC -> peak limiter -> AMBE encode
//   -> 5-slot packing -> YSF frame send
//
// Symmetric counterpart to RxSession. PipelineController starts and stops
// both sessions; neither session knows about the other.

#include <QObject>
#include <QAudioInput>
#include <QAudioDeviceInfo>
#include <QAudioOutput>
#include <QBuffer>
#include <QByteArray>
#include <QIODevice>
#include <memory>
#include <queue>
#include <mutex>
#include <thread>
#include <atomic>
#include <cstdint>
#include <vector>

#include "vocoder/AMBEVocoder.h"
#include "ysf/YSFFrameBuilder.h"

namespace PiDroid {

class YSFNetwork;

class TxSession : public QObject
{
    Q_OBJECT

public:
    explicit TxSession(AMBEVocoder* vocoder, QObject* parent = nullptr);
    ~TxSession() override;

    // Call before startPtt(). Sets up audio device.
    // deviceName: empty string = use heuristic/system default
    void initialize(const QString& callsign, const QString& deviceName = QString());

    // PTT press -- sends header, starts mic capture and encode thread.
    void startPtt(YSFNetwork* network);

    // PTT release -- joins encode thread, sends terminator.
    void stopPtt();

    // Tear down audio. Call on disconnect.
    void shutdown();

signals:
    void stateChanged(bool active);

    // Fired from onMicDataReady() on every mic callback (about every 40 ms)
    // for the GUI meter: raw mic level (dBFS) and the current ALC gain.
    void audioLevelUpdated(float rawRmsDbfs, float alcGain);

    // Audio device problems for the dashboard. isError=false: a warning
    // (fell back to the system default); true: the mic cannot be used.
    void audioNotice(const QString& text, bool isError);

private slots:
    void onMicDataReady();

private:
    void encodeLoop();
    void initializeAudio();
    bool buildInput(const QAudioDeviceInfo& inDev);
    void shutdownAudio();
    void playPttBeep();
    void prepareBeepOutput();
    void beginCapture();

    AMBEVocoder*  m_vocoder  = nullptr;
    YSFNetwork*   m_network  = nullptr;

    std::unique_ptr<YSFFrameBuilder> m_frameBuilder;
    std::unique_ptr<QAudioInput>     m_audioInput;
    QIODevice*                       m_micDevice = nullptr;

    std::queue<int16_t>  m_micQueue;
    std::mutex           m_micMutex;
    int                  m_micDecimation = 1;
    int                  m_micChannels   = 1;

    std::thread       m_encodeThread;
    std::atomic<bool> m_running{false};

    QString  m_callsign;
    QString  m_deviceName;
    QString  m_audioOutput;
    bool     m_inputIsDefault = true;

    // PTT beep (Qt output) and "waiting for the beep" state.
    QByteArray                    m_beepData;
    QBuffer                       m_beepBuf;
    std::unique_ptr<QAudioOutput> m_beepOut;
    bool                          m_starting = false;

    // Beep device and format, resolved once at connect (prepareBeepOutput).
    QAudioDeviceInfo              m_beepDevice;
    QAudioFormat                  m_beepFormat;
    bool                          m_beepReady = false;

    // -----------------------------------------------------------------------
    // ALC state
    // -----------------------------------------------------------------------
    bool     m_useAlc      = true;
    float    m_alcGain     = 1.0f;   // current gain factor
    float    m_alcRms      = 0.0f;   // running RMS estimate
    float    m_alcGainMin  = 99.0f;  // min gain seen this TX session
    float    m_alcGainMax  = 0.0f;   // max gain seen this TX session
    int      m_alcFrames   = 0;      // frames processed this TX session

    uint8_t  m_frameCtr = 0;
};

} // namespace PiDroid
