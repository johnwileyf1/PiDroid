// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

// include/core/RxSession.h

#include <QObject>
#include <QAudioOutput>
#include <QAudioFormat>
#include <QAudioDeviceInfo>
#include <QIODevice>
#include <QQueue>
#include <QTimer>
#include "core/PcmGain.h"
#include <vector>
#include <cstdint>
#include <string>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <queue>
#include <chrono>
#include <memory>

namespace PiDroid { class AMBEEngine; class RxRecorder; }

namespace PiDroid {

class PcmBuffer : public QIODevice
{
    Q_OBJECT
public:
    explicit PcmBuffer(QObject* parent = nullptr);

    void setOutputFormat(const QAudioFormat& fmt);
    void push(const int16_t* samples, std::size_t count);
    void clear();
    qint64 bytesAvailable() const override;

    // Receive statistics for the per-stream summary line. Each call
    // returns the value since the last call and starts over.
    std::size_t takeMaxDepth();
    unsigned    takeZeroReads();

    // Steady-feed playback support: take decoded audio without the
    // hold-off, already converted to the output format.
    qint64      readRaw(char* data, qint64 maxSize);
    std::size_t queuedSamples() const;   // 8 kHz samples waiting
    double      msSinceLastPush() const; // time since audio last arrived

protected:
    qint64 readData(char* data, qint64 maxSize) override;
    qint64 writeData(const char* data, qint64 maxSize) override;

private:
    QQueue<int16_t> m_queue;
    mutable std::mutex m_mutex;
    int             m_outRate     = 8000;
    int             m_outChannels = 1;
    bool            m_primed      = false;
    std::size_t     m_maxDepth    = 0;   // samples, guarded by m_mutex
    unsigned        m_zeroReads   = 0;   // reads that returned nothing
    std::chrono::steady_clock::time_point m_lastPush{};  // guarded by m_mutex
};

class RxSession : public QObject
{
    Q_OBJECT

public:
    RxSession(QObject* parent, AMBEEngine* engine);
    ~RxSession();

    // Build the audio output for the named device (empty = system default).
    // Call once per connect, before start(), so Settings changes take effect.
    // Does nothing while running.
    void initializeAudio(const QString& outputDeviceName);

    void start();
    void stop();

    // Silence the speaker without disturbing timing, buffering or the
    // level meter. Safe to call from any thread.
    void setMuted(bool m) { muted_ = m; }
    bool muted() const    { return muted_; }

    // Bytes per received AMBE frame: YSF 7 (default), DMR 9. Set before
    // start(); PipelineController takes it from the vocoder profile.
    void setFrameBytes(std::size_t n);
    std::size_t frameBytes() const { return frameBytes_.load(); }

    // Software volume on the decoded audio, in dB (0 = unchanged). PipelineController
    // sets it per mode: 0 for YSF, the [DMR] rxGainDb setting for DMR.
    void setGainDb(int db) { gainDb_ = db; gain_ = dbToLinear(db); }
    int  gainDb() const    { return gainDb_.load(); }

    // Playback cushion sizes used at start() (see core/PlaybackBuffer.h). The
    // PIDROID_RX_*_MS environment variables still override them for testing.
    void setPlayback(int jitterMs, int prerollMs, int refillMs)
    { defJitterMs_ = jitterMs; defPrerollMs_ = prerollMs; defRefillMs_ = refillMs; }

    // Spacing of network packets, for the receive statistics only (it does not
    // change playback): YSF 100 ms (5 frames), DMR 60 ms (3 frames).
    void setPacketMs(int ms) { packetMs_ = ms < 20 ? 20 : ms; }

    void streamStart(const QString& src);
    void streamEnd();

    // Slot for ModeNetwork::ambeFrameReceived: queues one AMBE frame.
    void onAmbeFrameReceived(const QByteArray& frame);

    // Slot for ModeNetwork::ambeFrameConcealed: one 20 ms frame is missing.
    // The two arguments choose one of four fills (see RxSession.cpp and
    // core/RxTickPlan.h). Either way the timeline stays whole.
    void onAmbeFrameConcealed(const QByteArray& repeat, bool plc);

signals:
    // RMS level (dBFS) of each decoded 20 ms audio frame, for the GUI
    // meter. Emitted from the decode thread; Qt queues it to the GUI.
    void rxLevelUpdated(float rmsDbfs);

    // Audio device problems for the dashboard. isError=false: a warning
    // (fell back to the system default); true: audio cannot be used.
    void audioNotice(const QString& text, bool isError);

private:
    void decodeThread();
    bool buildOutput(const QAudioDeviceInfo& outDev);
    void startOutputDevice();
    void feedTick();
    void appendAmbeBytes(const uint8_t* ambe, std::size_t len);
    void recNote(const std::string& text);   // a note for the recording (any thread)

    AMBEEngine*                   engine_;
    std::unique_ptr<PcmBuffer>    pcmBuf_;
    std::unique_ptr<QAudioOutput> audioOutput_;
    std::atomic<bool>             running_{false};
    std::atomic<bool>             muted_{false};
    static constexpr std::size_t  kMaxFrameBytes = 16;
    std::atomic<std::size_t>      frameBytes_{7};
    std::atomic<int>              packetMs_{100};
    std::atomic<int>              gainDb_{0};
    int                           defJitterMs_  = 80;     // YSF values until
    int                           defPrerollMs_ = 200;    // setPlayback() says
    int                           defRefillMs_  = 120;    // otherwise
    std::atomic<float>            gain_{1.0f};
    std::atomic<unsigned>         m_statLimited{0};   // samples held at full scale
    std::atomic<bool>             m_levelReset{false}; // new stream: leveler starts over
    std::atomic<float>            m_agcDb{0.0f};       // leveler gain, for the summary
    bool                          outputIsDefault_ = true;
    std::string                   activeSource_;

    // appendAmbeBytes() enqueues, decodeThread() dequeues frameBytes_ at a time.
    std::queue<uint8_t>     m_rxcodecq;
    std::queue<uint8_t>     m_rxkindq;   // one entry per queued frame, an RxTickPlan::Kind: 0 = decode it, 1 = play silence, 2 = old mode 3 (send to the chip, play the pitch fill), 3 = play the pitch fill, chip left alone
    std::mutex              m_codecMutex;
    std::condition_variable m_codecCv;

    std::thread m_decodeThread;

    // Recording for analysis (PIDROID_RX_RECORD=1): opened at the first
    // start(), written by the decode thread only, closed with the object.
    // Notes from the main thread wait in m_recNotes until the next tick.
    std::unique_ptr<RxRecorder> m_rec;
    std::mutex                  m_recMutex;
    std::vector<std::string>    m_recNotes;

    // ---- receive timing statistics (one summary line per stream) ----
    using StatClock = std::chrono::steady_clock;
    void statBegin();
    void statBeginLocked();               // caller holds m_statMutex
    void statPacket(std::size_t ambeQueuedBytes);
    void statEnd();

    std::mutex            m_statMutex;
    bool                  m_statActive      = false;
    StatClock::time_point m_statStart;
    StatClock::time_point m_statLastCall;   // last AMBE slot delivered
    StatClock::time_point m_statLastPkt;    // start of last packet burst
    unsigned              m_statPackets     = 0;
    unsigned              m_statGapsOver130 = 0;  // gaps > 130 ms
    double                m_statMaxGapMs    = 0.0;
    double                m_statDevSumMs    = 0.0;  // sum |gap - 100 ms|
    std::size_t           m_statMaxAmbeQ    = 0;    // bytes
    std::atomic<bool>     m_statLive{false};
    // Level of the decoded audio over the stream, before the software gain
    // (written by the decode thread under m_statMutex).
    double                m_statSumSq       = 0.0;  // sum of squared samples
    unsigned long long    m_statSamples     = 0;
    int                   m_statPeak        = 0;    // largest |sample|
    std::atomic<unsigned> m_statSinkIdle{0};

    // ---- steady-feed playback (main thread only) ----
    QIODevice*            outDev_          = nullptr;
    QTimer*               m_feedTimer      = nullptr;
    int                   m_jitterTargetMs = 80;    // sink fill
    int                   m_prerollMs      = 200;   // queued before a stream plays
    int                   m_refillMs       = 120;   // re-queued after an underrun
    int                   m_rebuildTargetMs = 200;
    bool                  m_rebuilding     = false;
    unsigned              m_feedRebuilds   = 0;
    bool                  m_feeding        = false;
    bool                  m_streamActive   = false;
    double                m_modelFillMs    = 0.0;
    StatClock::time_point m_feedLast;
    unsigned              m_feedUnderruns  = 0;
};

} // namespace PiDroid
