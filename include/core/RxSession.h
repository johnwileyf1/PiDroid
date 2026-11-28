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

namespace PiDroid { class AMBEEngine; }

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

    void streamStart(const QString& src);
    void streamEnd();

    // Slot for YSFNetwork::ambeFrameReceived: queues one 7-byte AMBE frame.
    void onAmbeFrameReceived(const QByteArray& frame);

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

    AMBEEngine*                   engine_;
    std::unique_ptr<PcmBuffer>    pcmBuf_;
    std::unique_ptr<QAudioOutput> audioOutput_;
    std::atomic<bool>             running_{false};
    std::atomic<bool>             muted_{false};
    bool                          outputIsDefault_ = true;
    std::string                   activeSource_;

    // appendAmbeBytes() enqueues, decodeThread() dequeues 7 at a time.
    std::queue<uint8_t>     m_rxcodecq;
    std::mutex              m_codecMutex;
    std::condition_variable m_codecCv;

    std::thread m_decodeThread;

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
    std::atomic<unsigned> m_statSinkIdle{0};

    // ---- steady-feed playback (main thread only) ----
    QIODevice*            outDev_          = nullptr;
    QTimer*               m_feedTimer      = nullptr;
    bool                  jitterOn_        = true;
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
