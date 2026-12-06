// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/core/RxSession.cpp

#include "core/RxSession.h"
#include "app/AppConfig.h"
#include "vocoder/AMBEEngine.h"
#include "utils/Logger.h"
#include "utils/LogMacros.h"
#include "core/AudioDeviceSelect.h"
#include "core/RxLeveler.h"
#include "core/PitchConcealer.h"
#include "core/RxRecorder.h"
#include "core/RxRecordPath.h"
#include "core/RxTickPlan.h"

#include <QAudioDeviceInfo>
#include <cstring>
#include <chrono>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace PiDroid {

// ---------------------------------------------------------------------------
// PcmBuffer
// ---------------------------------------------------------------------------

PcmBuffer::PcmBuffer(QObject* parent)
    : QIODevice(parent)
{
    open(QIODevice::ReadOnly);
}

void PcmBuffer::setOutputFormat(const QAudioFormat& fmt)
{
    m_outRate     = fmt.sampleRate();
    m_outChannels = fmt.channelCount();
}

// Playback starts once this much decoded audio is queued (60 ms at 8 kHz).
// It is also the cushion rebuilt after an underrun, so network jitter does
// not turn into stutter.
static constexpr int kHoldoffSamples = 480;

void PcmBuffer::push(const int16_t* samples, std::size_t count)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (std::size_t i = 0; i < count; ++i)
            m_queue.enqueue(samples[i]);
        if (static_cast<std::size_t>(m_queue.size()) > m_maxDepth)
            m_maxDepth = static_cast<std::size_t>(m_queue.size());
        m_lastPush = std::chrono::steady_clock::now();
    }
    // Wake the audio sink; it pulls only while data is available, so
    // playback follows the decoder instead of waiting for a large block pull.
    emit readyRead();
}

void PcmBuffer::clear()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_queue.clear();
    m_primed = false;
}

std::size_t PcmBuffer::takeMaxDepth()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    const std::size_t v = m_maxDepth;
    m_maxDepth = 0;
    return v;
}

unsigned PcmBuffer::takeZeroReads()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    const unsigned v = m_zeroReads;
    m_zeroReads = 0;
    return v;
}

std::size_t PcmBuffer::queuedSamples() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return static_cast<std::size_t>(m_queue.size());
}

double PcmBuffer::msSinceLastPush() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - m_lastPush).count();
}

qint64 PcmBuffer::readRaw(char* data, qint64 maxSize)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    const int factor            = m_outRate / 8000;
    const int channels          = m_outChannels;
    const qint64 bytesPerSample = static_cast<qint64>(sizeof(int16_t)) * factor * channels;
    if (bytesPerSample <= 0)
        return 0;
    const qint64 n = std::min<qint64>(m_queue.size(), maxSize / bytesPerSample);
    int16_t* out = reinterpret_cast<int16_t*>(data);
    for (qint64 i = 0; i < n; ++i) {
        const int16_t sample = m_queue.dequeue();
        for (int f = 0; f < factor; ++f)
            for (int ch = 0; ch < channels; ++ch)
                *out++ = sample;
    }
    return n * bytesPerSample;
}

qint64 PcmBuffer::bytesAvailable() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    qint64 avail = QIODevice::bytesAvailable();
    if (m_primed || m_queue.size() >= kHoldoffSamples)
        avail += static_cast<qint64>(m_queue.size()) *
                 (m_outRate / 8000) * m_outChannels * sizeof(int16_t);
    return avail;
}

qint64 PcmBuffer::readData(char* data, qint64 maxSize)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    // Return only real decoded audio, never padding. Upsample from 8 kHz mono
    // (chip output) to the device's native rate: each queued sample is written
    // factor x channels times.
    const int factor            = m_outRate / 8000;
    const int channels          = m_outChannels;
    const qint64 bytesPerSample = static_cast<qint64>(sizeof(int16_t)) * factor * channels;

    if (!m_primed) {
        if (m_queue.size() < kHoldoffSamples) {
            ++m_zeroReads;
            return 0;
        }
        m_primed = true;
    }

    const qint64 n = std::min<qint64>(m_queue.size(), maxSize / bytesPerSample);
    int16_t* out = reinterpret_cast<int16_t*>(data);
    for (qint64 i = 0; i < n; ++i) {
        const int16_t sample = m_queue.dequeue();
        for (int f = 0; f < factor; ++f)
            for (int ch = 0; ch < channels; ++ch)
                *out++ = sample;
    }

    if (m_queue.isEmpty())
        m_primed = false;   // underrun: rebuild the cushion before resuming
    return n * bytesPerSample;
}

qint64 PcmBuffer::writeData(const char*, qint64)
{
    return 0;
}

// ---------------------------------------------------------------------------
// RxSession
// ---------------------------------------------------------------------------

RxSession::RxSession(QObject* parent, AMBEEngine* engine)
    : QObject(parent)
    , engine_(engine)
{
    // The audio output is built by initializeAudio() at connect time,
    // after the settings have been loaded.
    LOG_INFO("RxSession", "constructed");
}

void RxSession::setFrameBytes(std::size_t n)
{
    if (running_.load()) return;          // fixed for the life of a session
    if (n < 1 || n > kMaxFrameBytes) return;
    frameBytes_ = n;
}

void RxSession::initializeAudio(const QString& outputDeviceName)
{
    if (running_.load()) return;

    const AudioPick pick =
        pickAudioDevice(QAudio::AudioOutput, outputDeviceName);
    if (pick.fellBack) {
        LOG_WARN("RxSession", pick.note.toStdString());
        emit audioNotice(pick.note, false);
    }
    outputIsDefault_ = pick.usingDefault;
    if (!buildOutput(pick.device))
        emit audioNotice(tr("No usable audio output device"), true);
}

bool RxSession::buildOutput(const QAudioDeviceInfo& outDev)
{
    outDev_ = nullptr;
    m_feeding = false;
    audioOutput_.reset();
    if (outDev.isNull()) {
        LOG_ERROR("RxSession", "no audio output device available");
        return false;
    }

    QAudioFormat fmt;
    fmt.setSampleRate(8000);
    fmt.setChannelCount(1);
    fmt.setSampleSize(16);
    fmt.setCodec("audio/pcm");
    fmt.setByteOrder(QAudioFormat::LittleEndian);
    fmt.setSampleType(QAudioFormat::SignedInt);

    LOG_INFO("RxSession", "audio output: " +
             outDev.deviceName().toStdString());

    QAudioFormat actualFmt = fmt;
    if (!outDev.isFormatSupported(fmt)) {
        actualFmt = outDev.nearestFormat(fmt);
        LOG_WARN("RxSession",
                 "8kHz not supported, using: " +
                 std::to_string(actualFmt.sampleRate()) + "Hz " +
                 std::to_string(actualFmt.channelCount()) + "ch");
    }

    LOG_INFO("RxSession", "actual output format: " +
             std::to_string(actualFmt.sampleRate()) + "Hz " +
             std::to_string(actualFmt.channelCount()) + "ch " +
             std::to_string(actualFmt.sampleSize()) + "bit");

    pcmBuf_ = std::make_unique<PcmBuffer>(this);
    pcmBuf_->setOutputFormat(actualFmt);

    audioOutput_ = std::make_unique<QAudioOutput>(outDev, actualFmt, this);
    audioOutput_->setVolume(AppConfig::instance().outputVolume() / 100.0);

    // Audio output buffer, 200 ms.
    const int bufMs = 200;
    int bufBytes = actualFmt.sampleRate() *
                   actualFmt.channelCount() *
                   (actualFmt.sampleSize() / 8) * bufMs / 1000;
    audioOutput_->setBufferSize(bufBytes);

    // Report a device that stops with an error while running (unplugged,
    // taken over by another program). Underruns are normal and ignored.
    connect(audioOutput_.get(), &QAudioOutput::stateChanged, this,
            [this](QAudio::State st) {
        if (st == QAudio::IdleState && m_statLive.load())
            ++m_statSinkIdle;
        if (st == QAudio::StoppedState) {   // push device goes away with the stream
            outDev_   = nullptr;
            m_feeding = false;
        }
        if (st != QAudio::StoppedState || !running_.load()) return;
        const QAudio::Error e = audioOutput_->error();
        if (e == QAudio::OpenError || e == QAudio::IOError ||
            e == QAudio::FatalError) {
            LOG_ERROR("RxSession", "audio output stopped, error " +
                      std::to_string(static_cast<int>(e)));
            emit audioNotice(
                tr("Audio output stopped - device unplugged or in use"), true);
        }
    });

    LOG_INFO("RxSession", "audio output ready, buffer=" +
             std::to_string(bufBytes) + " bytes (" +
             std::to_string(bufMs) + " ms)");
    return true;
}

RxSession::~RxSession()
{
    stop();
}

void RxSession::start()
{
    if (running_.load()) return;

    // m_jitterTargetMs = audio kept queued inside the sound-system stream
    // (it only grants ~120 ms). The network cushion is held in PcmBuffer:
    // sink fill, preroll (queued before a new stream plays) and refill
    // (re-queued after an underrun). The values come from setPlayback():
    // YSF 80 / 200 / 120, DMR from its setting.
    m_jitterTargetMs = defJitterMs_;
    m_prerollMs      = defPrerollMs_;
    m_refillMs       = defRefillMs_;
    m_prerollMs = std::max(m_prerollMs, m_jitterTargetMs);
    m_refillMs  = std::min(std::max(m_refillMs, m_jitterTargetMs), m_prerollMs);

    {
        std::lock_guard<std::mutex> lk(m_codecMutex);
        while (!m_rxcodecq.empty()) m_rxcodecq.pop();
        while (!m_rxkindq.empty())  m_rxkindq.pop();
    }

    if (!audioOutput_ || !pcmBuf_) {
        LOG_ERROR("RxSession", "start(): audio output not initialised");
        emit audioNotice(tr("Audio output not ready"), true);
        return;
    }

    pcmBuf_->clear();
    startOutputDevice();

    // The device can fail to open (busy, unplugged). If the configured one
    // would not open, retry once on the system default.
    if (audioOutput_->error() != QAudio::NoError && !outputIsDefault_) {
        LOG_WARN("RxSession", "audio output would not open, trying default");
        audioOutput_->stop();
        outputIsDefault_ = true;
        if (buildOutput(pickAudioDevice(QAudio::AudioOutput, QString()).device)) {
            emit audioNotice(
                tr("Audio output would not open - using system default"), false);
            pcmBuf_->clear();
            startOutputDevice();
        }
    }
    if (!audioOutput_ || audioOutput_->error() != QAudio::NoError) {
        LOG_ERROR("RxSession", "audio output cannot be opened");
        emit audioNotice(
            tr("Audio output cannot be opened - device busy or unavailable"),
            true);
        return;
    }
    running_ = true;

    // Recording for analysis (PIDROID_RX_RECORD=1, see core/RxRecorder.h): one
    // set of files per program run, kept open across transmissions.
    if (!m_rec) {
        const QString base = rxRecordBase();
        if (!base.isEmpty()) {
            auto r = std::make_unique<RxRecorder>();
            if (r->open(base.toStdString())) {
                m_rec = std::move(r);
                LOG_INFO("RxSession", "recording received audio to " + base.toStdString() +
                         "_played.wav, _chip.wav, _marks.txt");
            } else {
                LOG_WARN("RxSession", "cannot write the recording " + base.toStdString() + "_*.wav");
            }
        }
    }

    m_feeding       = false;
    m_modelFillMs   = 0.0;
    m_streamActive  = false;
    m_feedUnderruns = 0;
    m_feedRebuilds  = 0;
    m_rebuilding    = false;
    m_feedLast      = StatClock::now();
    if (outDev_) {
        if (!m_feedTimer) {
            m_feedTimer = new QTimer(this);
            m_feedTimer->setTimerType(Qt::PreciseTimer);
            m_feedTimer->setInterval(10);
            connect(m_feedTimer, &QTimer::timeout,
                    this, &RxSession::feedTick);
        }
        m_feedTimer->start();
    }
    LOG_INFO("RxSession", std::string("playback mode=") +
             (outDev_ ? "push" : "pull") +
             " sinkFill=" + std::to_string(m_jitterTargetMs) + "ms preroll=" +
             std::to_string(m_prerollMs) + "ms refill=" +
             std::to_string(m_refillMs) + "ms");

    m_decodeThread = std::thread(&RxSession::decodeThread, this);

    LOG_INFO("RxSession", "started");
}

void RxSession::stop()
{
    if (!running_.load()) return;

    running_ = false;
    m_codecCv.notify_all();

    if (m_decodeThread.joinable())
        m_decodeThread.join();

    if (m_feedTimer)
        m_feedTimer->stop();
    m_feeding = false;
    audioOutput_->stop();
    outDev_ = nullptr;
    pcmBuf_->clear();

    {
        std::lock_guard<std::mutex> lk(m_codecMutex);
        while (!m_rxcodecq.empty()) m_rxcodecq.pop();
        while (!m_rxkindq.empty())  m_rxkindq.pop();
    }

    activeSource_.clear();

    LOG_INFO("RxSession", "stopped");
}

void RxSession::streamStart(const QString& src)
{
    const std::string srcStd = src.toStdString();
    activeSource_ = srcStd;
    LOG_INFO("RxSession", "stream start from " + srcStd);
    recNote("stream start " + srcStd);
    statBegin();
    m_streamActive  = true;
    m_feedUnderruns = 0;
    m_feedRebuilds  = 0;
    // A transmission that starts while the previous one's feed is still
    // running (back-to-back, inside the linger window) would otherwise play
    // with no cushion. Hold the output on silence until the pre-roll is queued.
    if (m_feeding) {
        m_rebuilding      = true;
        m_rebuildTargetMs = m_prerollMs;
    }
}

void RxSession::streamEnd()
{
    LOG_INFO("RxSession", "stream end from " + activeSource_);
    recNote("stream end " + activeSource_);
    m_streamActive = false;
    statEnd();
    activeSource_.clear();
}

// ---------------------------------------------------------------------------
// appendAmbeBytes — called by YSFNetwork on the Qt main thread.
// Pushes 7 AMBE bytes per slot into the queue.
// YSFNetwork calls this 5 times per YSFD packet = 35 bytes queued per
// 100ms network packet. The decode thread processes 7 bytes every 20ms,
// producing continuous audio at the correct cadence.
// ---------------------------------------------------------------------------
void RxSession::appendAmbeBytes(const uint8_t* ambe, std::size_t len)
{
    if (!running_.load()) return;

    std::size_t depth = 0;
    {
        std::lock_guard<std::mutex> lk(m_codecMutex);
        for (std::size_t i = 0; i < len; ++i)
            m_rxcodecq.push(ambe[i]);
        const std::size_t fb = frameBytes_.load();
        for (std::size_t i = 0; i < (len + fb - 1) / fb; ++i)
            m_rxkindq.push(0);
        depth = m_rxcodecq.size();
    }
    m_codecCv.notify_one();
    statPacket(depth);
}

// A frame never arrived. Four ways to fill it (see ModeNetwork.h, DmrNetwork.h
// and core/RxTickPlan.h):
//   repeat non-empty, plc false: the last good frame is decoded like any other
//   repeat empty,     plc false: a marker for 20 ms of silence
//   repeat non-empty, plc true:  the frame is sent to the chip,
//                                its audio is thrown away and the speech just
//                                played is carried on
//   repeat empty,     plc true:  the speech just played is carried on and the
//                                chip is left alone
// Not counted as a received packet.
void RxSession::onAmbeFrameConcealed(const QByteArray& repeat, bool plc)
{
    if (!running_.load()) return;
    const std::size_t fb = frameBytes_.load();
    const bool haveFrame = repeat.size() >= int(fb);
    const uint8_t kind = haveFrame ? (plc ? uint8_t(RxTickPlan::FeedAndPitch) : uint8_t(RxTickPlan::Decode))
                                   : (plc ? uint8_t(RxTickPlan::Pitch)        : uint8_t(RxTickPlan::Silence));
    {
        std::lock_guard<std::mutex> lk(m_codecMutex);
        for (std::size_t i = 0; i < fb; ++i)
            m_rxcodecq.push(haveFrame ? uint8_t(repeat[int(i)]) : uint8_t(0));
        m_rxkindq.push(kind);
    }
    m_codecCv.notify_one();
}

// A note for the recording, from the main thread. The decode thread writes it
// at its next tick, so the position in the files is right to within 20 ms.
void RxSession::recNote(const std::string& text)
{
    if (!m_rec) return;
    std::lock_guard<std::mutex> lk(m_recMutex);
    if (m_recNotes.size() < 256) m_recNotes.push_back(text);
}

// ---------------------------------------------------------------------------
// decodeThread -- pipelined 20ms timer loop.
// process_rx_data() architecture.
//
// YSFNetwork queues 5 x 7 = 35 bytes per 100ms YSFD packet.
// This thread dequeues one 7-byte frame every 20ms tick and sends it
// to the chip via decodeAsync(). The chip responds ~24ms later and
// getAudio() picks up the PCM on the next tick.
//
// Result: 5 decode requests per 100ms network packet, each producing
// 20ms of audio = continuous 100ms audio output per packet.
// PcmBuffer plays audio as it arrives, after a 60 ms hold-off that
// absorbs minor timing jitter.
// ---------------------------------------------------------------------------
void RxSession::decodeThread()
{
    LOG_INFO("RxSession", "decode thread started");

    // Receive leveler (see RxLeveler.h).
    RxLeveler      leveler;
    PitchConcealer concealer;
    RxTickPlan     plan;              // keeps chip replies and fills in the order the frames were taken
    RxRecorder*    rec = m_rec.get(); // null unless PIDROID_RX_RECORD is set
    {
        char b[160];
        std::snprintf(b, sizeof(b),
                      "RX leveler: %s (target %.0f dBFS, gain %+.0f..%+.0f dB)",
                      leveler.enabled() ? "on" : "off",
                      double(RxLeveler::kTargetDb),
                      double(RxLeveler::kMinGainDb), double(RxLeveler::kMaxGainDb));
        LOG_INFO("RxSession", b);
    }

    using clock = std::chrono::steady_clock;
    using ms    = std::chrono::milliseconds;
    constexpr ms TICK_INTERVAL{20};

    const std::size_t AMBE_FRAME_BYTES = frameBytes_.load();

    // Flush any stale chip output before the first request
    if (engine_) {
        engine_->flushStale();
    }

    while (running_.load()) {

        auto tickStart = clock::now();
        plan.beginTick();

        if (m_levelReset.exchange(false))
            leveler.reset();

        if (rec) {                    // notes from the main thread: call start and end, underruns
            std::vector<std::string> notes;
            {
                std::lock_guard<std::mutex> nl(m_recMutex);
                notes.swap(m_recNotes);
            }
            for (const std::string& n : notes) rec->mark(n);
        }

        // --- STEP 1: SEND ---
        // Dequeue one AMBE frame (YSF 7 bytes, DMR 9) and send to chip
        // (non-blocking).
        {
            uint8_t ambe[kMaxFrameBytes] = {0};
            bool gotFrame = false;
            uint8_t kind = 0;

            {
                std::lock_guard<std::mutex> lk(m_codecMutex);
                if (m_rxcodecq.size() >= AMBE_FRAME_BYTES) {
                    for (std::size_t i = 0; i < AMBE_FRAME_BYTES; ++i) {
                        ambe[i] = m_rxcodecq.front();
                        m_rxcodecq.pop();
                    }
                    if (!m_rxkindq.empty()) {
                        kind = m_rxkindq.front();
                        m_rxkindq.pop();
                    }
                    gotFrame = true;
                }
            }

            // A real frame (or a repeat that is to be decoded) goes to the chip.
            // A silence or pitch fill does not; it is played in STEP 3 when
            // its turn comes.
            if (gotFrame && plan.onDequeued(kind) && engine_)
                engine_->decodeAsync(ambe, AMBE_FRAME_BYTES);
        }

        // --- STEP 2: RECEIVE ---
        // Poll for any PCM response the chip has ready (5ms timeout).
        // Response arrives ~24ms after send — one tick later.
        // Push to audio buffer when available.
        if (engine_) {
            int16_t pcm[160];
            std::size_t outSamples = 0;
            const bool gotAudio = engine_->getAudio(pcm, outSamples) && outSamples > 0;
            if (gotAudio) {
                if (rec) rec->chip(pcm, outSamples);
                const uint8_t replyKind = plan.onReply();
                if (replyKind == RxTickPlan::FeedAndPitch) {
                    // The old mode 3: the chip's audio is not used. Carry on
                    // from the speech just played, at the level it had.
                    concealer.conceal(pcm, outSamples);
                    leveler.afterConcealed(pcm[outSamples - 1]);
                    if (rec) rec->played(pcm, outSamples, 'p');
                    if (muted_.load()) {
                        int16_t silent[160] = {0};
                        pcmBuf_->push(silent, outSamples);
                    } else {
                        pcmBuf_->push(pcm, outSamples);
                    }
                    outSamples = 0;
                }
            }
            if (gotAudio && outSamples > 0) {
                // Level of the chip output, before the software gain, for the
                // stream summary (average and peak).
                {
                    int    pk = 0;
                    double ss = 0.0;
                    for (std::size_t i = 0; i < outSamples; ++i) {
                        const int a = std::abs(int(pcm[i]));
                        if (a > pk) pk = a;
                        ss += double(pcm[i]) * double(pcm[i]);
                    }
                    std::lock_guard<std::mutex> sl(m_statMutex);
                    if (m_statActive) {
                        m_statSumSq   += ss;
                        m_statSamples += outSamples;
                        if (pk > m_statPeak) m_statPeak = pk;
                    }
                }
                m_statLimited += leveler.process(pcm, outSamples, gain_.load());
                m_agcDb = leveler.gainDb();
                concealer.feed(pcm, outSamples);        // what was played, for the next gap
                if (rec) rec->played(pcm, outSamples, 'r');
                if (muted_.load()) {
                    // Muted: same amount of audio, but silent, so buffering
                    // and timing are unchanged. The meter below still reads
                    // the real level.
                    int16_t silent[160] = {0};
                    pcmBuf_->push(silent, outSamples);
                } else {
                    pcmBuf_->push(pcm, outSamples);
                }

                // Level of this 20 ms frame for the dashboard meter.
                double sumSq = 0.0;
                for (std::size_t i = 0; i < outSamples; ++i)
                    sumSq += double(pcm[i]) * double(pcm[i]);
                const double rms = std::sqrt(sumSq / double(outSamples) + 1.0);
                emit rxLevelUpdated(
                    static_cast<float>(20.0 * std::log10(rms / 32768.0)));
            }
        }

        // --- STEP 3: FILLS ---
        // A lost frame that is not sent to the chip is played here, when its
        // turn has come: after the chip's reply to the frame before it and
        // before the reply to the frame after it (RxTickPlan keeps the order).
        for (uint8_t f = plan.nextFill(); f != RxTickPlan::kNone; f = plan.nextFill()) {
            int16_t fill[160];
            if (f == RxTickPlan::Pitch) {
                // Carry on from the speech just played; the chip is left alone.
                concealer.conceal(fill, 160);
                leveler.afterConcealed(fill[159]);
            } else {
                leveler.silence(fill, 160);
            }
            if (rec) rec->played(fill, 160, f == RxTickPlan::Pitch ? 'p' : 's');
            if (pcmBuf_) {
                if (muted_.load()) {
                    int16_t silent[160] = {0};
                    pcmBuf_->push(silent, 160);
                } else {
                    pcmBuf_->push(fill, 160);
                }
            }
        }

        // --- TICK RATE LIMIT ---
        auto elapsed = clock::now() - tickStart;
        if (elapsed < TICK_INTERVAL) {
            std::this_thread::sleep_for(TICK_INTERVAL - elapsed);
        }
    }

    if (plan.lostReplies() > 0)
        LOG_WARN("RxSession", "decode thread: " + std::to_string(plan.lostReplies()) +
                 " chip reply(ies) never arrived");
    LOG_INFO("RxSession", "decode thread stopped");
}


// ---------------------------------------------------------------------------
// Receive timing statistics. One INFO line per stream, written at stream end:
//   pkts / expected  network packets seen vs. what the duration implies
//                    (YSF 100 ms apart, DMR 60 ms); a shortfall means packets
//                    were lost
//   maxGap, gaps>    longest arrival gap, and how many were over 1.3 x the
//                    packet spacing (130 ms YSF, 78 ms DMR)
//   jitter           average |gap - packet spacing|
//   ambeQ(max)       deepest the AMBE queue got, in 7-byte frames
//   pcmQ(max)        deepest the decoded-audio queue got, in ms
//   sinkIdle         times the audio output ran dry during the stream
//   zeroReads        times the audio output asked and got nothing
//   rxAvg, rxPeak    level of the decoded audio before the software gain:
//                    average (RMS) and highest sample, in dBFS
// ---------------------------------------------------------------------------
void RxSession::statBeginLocked()
{
    const auto now = StatClock::now();
    m_statActive      = true;
    m_statStart       = now;
    m_statLastCall    = now;
    m_statLastPkt     = now;
    m_statPackets     = 0;
    m_statGapsOver130 = 0;
    m_statMaxGapMs    = 0.0;
    m_statDevSumMs    = 0.0;
    m_statMaxAmbeQ    = 0;
    m_statSinkIdle    = 0;
    m_statLimited     = 0;
    m_levelReset      = true;
    m_statSumSq       = 0.0;
    m_statSamples     = 0;
    m_statPeak        = 0;
    m_statLive        = true;
    if (pcmBuf_) {
        pcmBuf_->takeMaxDepth();     // discard anything left over
        pcmBuf_->takeZeroReads();
    }
}

void RxSession::statBegin()
{
    std::lock_guard<std::mutex> lk(m_statMutex);
    statBeginLocked();
}

void RxSession::statPacket(std::size_t ambeQueuedBytes)
{
    const auto now = StatClock::now();
    const double pktMs = double(packetMs_.load());
    std::lock_guard<std::mutex> lk(m_statMutex);

    if (!m_statActive)
        statBeginLocked();           // joined a stream after its header

    if (ambeQueuedBytes > m_statMaxAmbeQ)
        m_statMaxAmbeQ = ambeQueuedBytes;

    // YSFNetwork hands over the 5 AMBE slots of one network packet back to
    // back; calls within 20 ms of the previous one belong to the same packet.
    const double sinceCallMs =
        std::chrono::duration<double, std::milli>(now - m_statLastCall).count();
    m_statLastCall = now;
    if (m_statPackets > 0 && sinceCallMs < 20.0)
        return;

    if (m_statPackets > 0) {
        const double gapMs =
            std::chrono::duration<double, std::milli>(now - m_statLastPkt).count();
        if (gapMs > m_statMaxGapMs)
            m_statMaxGapMs = gapMs;
        if (gapMs > 1.3 * pktMs)
            ++m_statGapsOver130;
        m_statDevSumMs += std::fabs(gapMs - pktMs);
    }
    m_statLastPkt = now;
    ++m_statPackets;
}

void RxSession::statEnd()
{
    const auto now = StatClock::now();
    std::lock_guard<std::mutex> lk(m_statMutex);
    if (!m_statActive)
        return;
    m_statActive = false;
    m_statLive   = false;

    const double durS =
        std::chrono::duration<double>(now - m_statStart).count();
    const std::size_t pcmDepth = pcmBuf_ ? pcmBuf_->takeMaxDepth() : 0;
    const unsigned    zeroReads = pcmBuf_ ? pcmBuf_->takeZeroReads() : 0;
    const double jitterMs =
        m_statPackets > 1 ? m_statDevSumMs / double(m_statPackets - 1) : 0.0;
    const double pktMs = double(packetMs_.load());

    const double avgDb = m_statSamples > 0
        ? 10.0 * std::log10(m_statSumSq / double(m_statSamples) / (32768.0 * 32768.0) + 1e-12)
        : -99.0;
    const double peakDb = m_statPeak > 0
        ? 20.0 * std::log10(double(m_statPeak) / 32768.0) : -99.0;

    char buf[480];
    std::snprintf(buf, sizeof(buf),
                  "RX summary: dur=%.1fs pkts=%u (~%.0f expected) "
                  "maxGap=%.0fms gaps>%.0fms=%u jitter=%.1fms "
                  "ambeQ(max)=%u frames pcmQ(max)=%ums sinkIdle=%u zeroReads=%u "
                  "rxAvg=%.1fdBFS rxPeak=%.1fdBFS gain=%+ddB agc=%+.1fdB limited=%u",
                  durS, m_statPackets, durS * 1000.0 / pktMs,
                  m_statMaxGapMs, 1.3 * pktMs, m_statGapsOver130, jitterMs,
                  unsigned(m_statMaxAmbeQ / frameBytes_.load()), unsigned(pcmDepth / 8),
                  m_statSinkIdle.load(), zeroReads,
                  avgDb, peakDb, gainDb_.load(), double(m_agcDb.load()), m_statLimited.load());
    LOG_INFO("RxSession", buf);
    std::snprintf(buf, sizeof(buf),
                  "RX jitter: mode=%s sinkFill=%dms preroll=%dms refill=%dms "
                  "underruns=%u rebuilds=%u",
                  outDev_ ? "push" : "pull",
                  m_jitterTargetMs, m_prerollMs, m_refillMs,
                  m_feedUnderruns, m_feedRebuilds);
    LOG_INFO("RxSession", buf);
    m_feedUnderruns = 0;
    m_feedRebuilds  = 0;
}

// ---------------------------------------------------------------------------
// Steady-feed playback. A 10 ms timer on the main thread keeps about
// m_jitterTargetMs of audio queued in the output device and writes it in
// 20 ms chunks. The queue depth is modelled from elapsed time (the output
// consumes in real time) so it does not depend on the sound system's own
// free-space reporting.
//   - A new stream waits until the target depth is queued before playing.
//   - Mid-stream, if the decoded-audio queue is empty and the output is
//     nearly empty, a 20 ms block of silence is written so the output never
//     stalls and restarts (counted as an underrun).
//   - When the stream has ended and the queue is empty, feeding stops.
// ---------------------------------------------------------------------------
void RxSession::startOutputDevice()
{
    // main.cpp sets PULSE_LATENCY_MSEC=40 for the whole program so the mic
    // stays responsive. The sound system applies that to the speaker stream
    // as well, and it overrides setBufferSize(), which leaves playback with
    // only about 40 ms of buffer. Ask for a deeper buffer for this one
    // stream, then put the setting back.
    const int sinkMs = 200;
    const bool       hadEnv   = qEnvironmentVariableIsSet("PULSE_LATENCY_MSEC");
    const QByteArray savedEnv = qgetenv("PULSE_LATENCY_MSEC");
    if (sinkMs > 0)
        qputenv("PULSE_LATENCY_MSEC", QByteArray::number(sinkMs));

    outDev_ = nullptr;
    outDev_ = audioOutput_->start();              // push mode
    if (!outDev_)
        audioOutput_->start(pcmBuf_.get());       // fall back to pull mode

    if (sinkMs > 0) {
        if (hadEnv) qputenv("PULSE_LATENCY_MSEC", savedEnv);
        else        qunsetenv("PULSE_LATENCY_MSEC");
    }

    // What the sound system actually granted (bytes; 16 bytes = 1 ms at
    // 8 kHz mono). This is the number that matters, not what was asked for.
    LOG_INFO("RxSession", "output stream: asked " + std::to_string(sinkMs) +
             " ms, granted buffer=" + std::to_string(audioOutput_->bufferSize()) +
             " bytes, free=" + std::to_string(audioOutput_->bytesFree()) + " bytes");
}

void RxSession::feedTick()
{
    if (!running_.load() || !audioOutput_ || !outDev_ || !pcmBuf_)
        return;

    const auto now = StatClock::now();
    const double dtMs =
        std::chrono::duration<double, std::milli>(now - m_feedLast).count();
    m_feedLast = now;
    m_modelFillMs = std::max(0.0, m_modelFillMs - dtMs);

    const QAudioFormat f = audioOutput_->format();
    const int frameBytes = f.channelCount() * (f.sampleSize() / 8);
    const int bytesPerMs = f.sampleRate() * frameBytes / 1000;
    if (frameBytes <= 0 || bytesPerMs <= 0)
        return;
    const int chunkMs    = 20;
    const int chunkBytes = chunkMs * bytesPerMs;

    // A transmission is "live" while decoded audio keeps arriving. Playback
    // does not depend on the header or terminator packet: either can be lost
    // on WiFi, and a mid-stream join never sees the header at all.
    static constexpr double kLingerMs = 300.0;
    const bool        live   = pcmBuf_->msSinceLastPush() < kLingerMs;
    const std::size_t queued = pcmBuf_->queuedSamples();

    if (!m_feeding) {
        // 8 kHz samples queued -> ms (8 samples per ms). Start when the
        // cushion is full, or when a short remainder is waiting and nothing
        // more is coming.
        const double queuedMs = double(queued) / 8.0;
        if (queuedMs >= m_prerollMs || (!live && queued > 0)) {
            m_feeding     = true;
            m_rebuilding  = false;
            m_modelFillMs = 0.0;
        } else {
            return;
        }
    }

    int freeBytes = audioOutput_->bytesFree();
    QByteArray buf(chunkBytes, 0);

    for (int guard = 0; guard < 16 && m_modelFillMs < m_jitterTargetMs; ++guard) {
        // Top up with whatever fits (down to 5 ms) instead of waiting for a
        // whole 20 ms of room.
        int want = std::min(chunkBytes, freeBytes);
        want -= want % frameBytes;
        if (want < 5 * bytesPerMs)
            break;

        buf.fill(0);
        qint64 toWrite = 0;

        // After an underrun (or when a new stream starts while the feed is
        // still running) keep the output on silence until enough audio is
        // queued to ride out the next network stall.
        if (m_rebuilding) {
            const double qMs = double(pcmBuf_->queuedSamples()) / 8.0;
            if (qMs >= m_rebuildTargetMs || !live) {
                m_rebuilding = false;
            } else {
                if (m_modelFillMs >= chunkMs)
                    break;                  // output still has silence queued
                toWrite = want;
            }
        }
        if (!m_rebuilding) {
            toWrite = pcmBuf_->readRaw(buf.data(), want);
            if (toWrite <= 0) {
                if (!live) {                // nothing has arrived for a while: done
                    m_feeding = false;
                    break;
                }
                if (m_modelFillMs >= chunkMs)   // output still has audio; wait
                    break;
                toWrite = want;             // gap: keep the output running on silence
                recNote("underrun");
                if (m_statLive.load())
                    ++m_feedUnderruns;
                ++m_feedRebuilds;
                m_rebuilding      = true;   // refill before resuming
                m_rebuildTargetMs = m_refillMs;
            }
        }

        const qint64 w = outDev_->write(buf.constData(), toWrite);
        if (w <= 0)
            break;
        freeBytes     -= int(w);
        m_modelFillMs += double(w) / double(bytesPerMs);
    }
}

void RxSession::onAmbeFrameReceived(const QByteArray& frame)
{
    appendAmbeBytes(reinterpret_cast<const uint8_t*>(frame.constData()),
                    static_cast<std::size_t>(frame.size()));
}

} // namespace PiDroid