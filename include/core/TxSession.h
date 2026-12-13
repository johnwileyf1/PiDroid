// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
// include/core/TxSession.h
//
// TxSession -- owns the complete TX pipeline:
//   mic capture -> input pad -> ALC -> peak limiter -> AMBE encode
//   -> packing (YSF 5 frames, DMR 3 frames) -> frame send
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
#include "core/TxLeveler.h"
#include <memory>
#include <queue>
#include <mutex>
#include <thread>
#include <atomic>
#include <cstdint>
#include <vector>

#include "vocoder/AMBEVocoder.h"
#include "core/ModeFramer.h"

namespace PiDroid {

class ModeNetwork;

class TxSession : public QObject
{
    Q_OBJECT

public:
    // The level the transmit ALC aims for (dBFS RMS); the dial marks it.
    static float alcTargetDbfs();
    explicit TxSession(AMBEVocoder* vocoder, QObject* parent = nullptr);
    ~TxSession() override;

    // Call before startPtt(). Sets up audio device.
    // deviceName: empty string = use heuristic/system default
    void initialize(const QString& callsign, const QString& deviceName = QString());

    // PTT press -- sends header, starts mic capture and encode thread.
    void startPtt(ModeNetwork* network);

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
    ModeNetwork*  m_network  = nullptr;

    std::unique_ptr<ModeFramer>      m_framer;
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
    TxLeveler m_leveler;             // pad, high-pass, ALC and limiter (guarded by m_micMutex)
    float    m_alcGain     = 1.0f;   // current gain factor
    float    m_alcGainMin  = 99.0f;  // min gain seen this TX session
    float    m_alcGainMax  = 0.0f;   // max gain seen this TX session
    int      m_alcFrames   = 0;      // frames processed this TX session

    // Level statistics for the TX summary line, per over. Written by
    // onMicDataReady() (main thread), read after the mic is disconnected.
    float    m_txRawPeak    = 0.0f;  // largest |raw mic sample|
    float    m_txOutPeak    = 0.0f;  // largest |sample| after pad and ALC, before the limiter
    float    m_txSentPeak   = 0.0f;  // largest |sample| actually sent to the vocoder
    unsigned m_txRawClips   = 0;     // raw mic samples at full scale
    unsigned m_txLimited    = 0;     // samples the ALC peak limiter held back
    unsigned long m_txSamples = 0;

    uint8_t  m_frameCtr = 0;
};

} // namespace PiDroid
