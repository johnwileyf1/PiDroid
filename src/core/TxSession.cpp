// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/core/TxSession.cpp

#include "core/TxSession.h"
#include "app/AppConfig.h"
#include "core/ModeNetwork.h"
#include "ysf/YsfModeFramer.h"
#include "dmr/DmrModeFramer.h"
#include "utils/Logger.h"
#include "utils/LogMacros.h"
#include "core/AudioDeviceSelect.h"
#include "core/TxLeveler.h"

#include <QAudioDeviceInfo>
#include <QByteArray>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <cstring>
#include <chrono>
#include <vector>

namespace PiDroid {

namespace {

QByteArray toQByteArray(const std::vector<uint8_t>& v)
{
    QByteArray ba;
    ba.resize(static_cast<int>(v.size()));
    std::memcpy(ba.data(), v.data(), v.size());
    return ba;
}

void clearQueue(std::queue<int16_t>& q)
{
    while (!q.empty()) q.pop();
}

// ---------------------------------------------------------------------------
// ALC tuning. The mic signal is scaled by kInputPad (-12 dB) and then by the
// ALC gain, so the net change from the raw mic is gain * kInputPad. Settings
// are read once from the environment, so they can be tuned by ear without a
// rebuild:
//   PIDROID_ALC_TARGET_DBFS   output RMS the ALC aims for        (default -20)
//   PIDROID_ALC_MAX_GAIN_DB   most net gain it may add            (default +18)
//   PIDROID_ALC_GATE_DBFS     raw mic RMS below which the gain holds, so
//                             pauses do not pump up the noise    (default -48)
//   PIDROID_TX_CEILING_DBFS   peak ceiling of the look-ahead limiter (default -2)
//   PIDROID_TX_HPF_HZ         high-pass corner, 0 = off          (default 100)
//   PIDROID_TX_LEGACY=1       the v3.0.2 chain: no high-pass, hard clip at
//                             -1 dBFS. For comparing on the air.
// ---------------------------------------------------------------------------
constexpr float kInputPad = 0.25f;

float envFloat(const char* name, float def, float lo, float hi)
{
    const QByteArray v = qgetenv(name);
    if (v.isEmpty()) return def;
    bool ok = false;
    const float f = v.toFloat(&ok);
    if (!ok) return def;
    return std::max(lo, std::min(hi, f));
}

struct AlcParams
{
    float targetDbfs;
    float maxNetDb;
    float gateDbfs;
    float ceilingDbfs;
    float hpfHz;
    bool  legacy;
};

const AlcParams& alcParams()
{
    static const AlcParams p = [] {
        AlcParams a;
        a.targetDbfs  = envFloat("PIDROID_ALC_TARGET_DBFS", -20.0f, -40.0f, -6.0f);
        a.maxNetDb    = envFloat("PIDROID_ALC_MAX_GAIN_DB",  18.0f,  -6.0f, 24.0f);
        a.gateDbfs    = envFloat("PIDROID_ALC_GATE_DBFS",   -48.0f, -80.0f, -20.0f);
        a.ceilingDbfs = envFloat("PIDROID_TX_CEILING_DBFS",  -2.0f, -12.0f,  -1.0f);
        a.hpfHz       = envFloat("PIDROID_TX_HPF_HZ",       100.0f,   0.0f, 300.0f);
        a.legacy      = qEnvironmentVariableIntValue("PIDROID_TX_LEGACY") == 1;
        return a;
    }();
    return p;
}

TxLeveler::Params levelerParams(bool useAlc)
{
    const AlcParams& a = alcParams();
    TxLeveler::Params p;
    p.sampleRate  = 8000.0f;
    p.inputPad    = kInputPad;
    p.alc         = useAlc;
    p.targetDbfs  = a.targetDbfs;
    p.maxNetDb    = a.maxNetDb;
    p.gateDbfs    = a.gateDbfs;
    p.ceilingDbfs = a.ceilingDbfs;
    p.hpf         = !a.legacy && a.hpfHz > 0.0f;
    p.hpfHz       = a.hpfHz > 0.0f ? a.hpfHz : 100.0f;
    p.limiter     = !a.legacy;
    return p;
}

std::string describeAlc()
{
    const AlcParams& a = alcParams();
    std::ostringstream s;
    s << std::fixed << std::setprecision(1)
      << "ALC settings: target=" << a.targetDbfs << " dBFS, max net gain="
      << a.maxNetDb << " dB, gate=" << a.gateDbfs << " dBFS raw";
    if (a.legacy)
        s << ", chain=legacy (no high-pass, hard clip at -1 dBFS)";
    else
        s << ", high-pass=" << (a.hpfHz > 0.0f ? a.hpfHz : 0.0f)
          << " Hz, limiter ceiling=" << a.ceilingDbfs << " dBFS (look-ahead 5 ms)";
    return s.str();
}

} // namespace

float TxSession::alcTargetDbfs() { return alcParams().targetDbfs; }

TxSession::TxSession(AMBEVocoder* vocoder, QObject* parent)
    : QObject(parent)
    , m_vocoder(vocoder)
{
    LOG_INFO("TxSession", "constructed");
}

TxSession::~TxSession()
{
    stopPtt();
    shutdownAudio();
}

void TxSession::initialize(const QString& callsign, const QString& deviceName)
{
    m_callsign     = callsign;
    m_deviceName   = deviceName;
    m_audioOutput  = AppConfig::instance().audioOutputDevice();
    m_useAlc       = AppConfig::instance().useAlc();
    m_leveler.configure(levelerParams(m_useAlc));
    m_alcGain      = 1.0f / kInputPad;   // net 0 dB until the ALC settles
    m_alcGainMin   = 99.0f;
    m_alcGainMax   = 0.0f;
    m_alcFrames    = 0;
    LOG_INFO("TxSession", describeAlc());
    // Mode choice (YSF or DMR) is made here, from the mode of this link.
    {
        const AppConfig& cfg = AppConfig::instance();
        if (cfg.mode() == Mode::Dmr) {
            const uint32_t dst = cfg.dmrTalkgroup();
            const bool priv = DmrModeFramer::isPrivateTarget(dst);
            const bool termLc = false;   // empty terminator, as the example client sends
            m_framer = std::make_unique<DmrModeFramer>(cfg.dmrId(), dst, priv, termLc);
            LOG_INFO("TxSession", "DMR transmit: DMR ID " + std::to_string(cfg.dmrId()) +
                     (priv ? " -> private call " : " -> TG ") + std::to_string(dst) +
                     (termLc ? ", terminator with LC" : ""));
        } else {
            m_framer = std::make_unique<YsfModeFramer>(
                                 callsign.toStdString(), "ALL       ");
        }
    }
    initializeAudio();
    LOG_INFO("TxSession", "initialized callsign=" + callsign.toStdString());
}

void TxSession::shutdown()
{
    stopPtt();
    shutdownAudio();
    m_framer.reset();
    LOG_INFO("TxSession", "shutdown");
}

// ---------------------------------------------------------------------------
// initializeAudio
// ---------------------------------------------------------------------------
void TxSession::initializeAudio()
{
    const AudioPick pick = pickAudioDevice(QAudio::AudioInput, m_deviceName);
    if (pick.fellBack) {
        LOG_WARN("TxSession", pick.note.toStdString());
        emit audioNotice(pick.note, false);
    }
    m_inputIsDefault = pick.usingDefault;
    if (!buildInput(pick.device))
        emit audioNotice(tr("No usable microphone device"), true);
    prepareBeepOutput();
}

bool TxSession::buildInput(const QAudioDeviceInfo& inDev)
{
    m_micDevice = nullptr;
    m_audioInput.reset();
    if (inDev.isNull()) {
        LOG_ERROR("TxSession", "no audio input device available");
        return false;
    }

    QAudioFormat fmt;
    fmt.setSampleRate(8000);
    fmt.setChannelCount(1);
    fmt.setSampleSize(16);
    fmt.setCodec("audio/pcm");
    fmt.setByteOrder(QAudioFormat::LittleEndian);
    fmt.setSampleType(QAudioFormat::SignedInt);

    LOG_INFO("TxSession", "audio input: " + inDev.deviceName().toStdString());

    if (!inDev.isFormatSupported(fmt)) {
        fmt = inDev.nearestFormat(fmt);
        LOG_WARN("TxSession",
                 "8kHz mic not supported, using nearest: " +
                 std::to_string(fmt.sampleRate()) + "Hz");
    }

    m_audioInput = std::make_unique<QAudioInput>(inDev, fmt, this);
    m_audioInput->setVolume(AppConfig::instance().inputVolume() / 100.0);
    // About 40 ms of audio (but never more than 1280 bytes) so the
    // level meter updates quickly; at 8 kHz mono 16-bit this is 640 bytes.
    m_audioInput->setBufferSize(
        std::min(1280, fmt.sampleRate() * fmt.channelCount() * 2 / 25));

    m_micDecimation = fmt.sampleRate() / 8000;
    m_micChannels   = fmt.channelCount();

    LOG_INFO("TxSession",
             "audio initialized -- " + std::to_string(fmt.sampleRate()) +
             "Hz " + std::to_string(fmt.channelCount()) + "ch" +
             " decimation=" + std::to_string(m_micDecimation));
    return true;
}

// ---------------------------------------------------------------------------
// shutdownAudio
// ---------------------------------------------------------------------------
void TxSession::shutdownAudio()
{
    m_beepReady = false;
    m_beepOut.reset();
    m_beepBuf.close();
    if (m_audioInput) {
        if (m_micDevice) {
            m_micDevice->disconnect();
            m_micDevice = nullptr;
        }
        m_audioInput->stop();
        m_audioInput.reset();
    }
    std::lock_guard<std::mutex> lk(m_micMutex);
    clearQueue(m_micQueue);
}

// ---------------------------------------------------------------------------
// onMicDataReady -- Qt main thread, called by QAudioInput readyRead signal
// ---------------------------------------------------------------------------
void TxSession::onMicDataReady()
{
    if (!m_micDevice || !m_running.load()) return;

    QByteArray data = m_micDevice->readAll();
    if (data.isEmpty()) return;

    const int16_t* samples =
        reinterpret_cast<const int16_t*>(data.constData());
    int count = data.size() / static_cast<int>(sizeof(int16_t));

    float diagRawSumSq = 0.0f;
    float diagOutSumSq = 0.0f;
    int   diagCount    = 0;

    std::lock_guard<std::mutex> lk(m_micMutex);
    for (int i = 0; i < count; i += m_micDecimation * m_micChannels) {
        const float raw = static_cast<float>(samples[i]);

        diagRawSumSq += raw * raw;
        ++diagCount;

        {
            const float a = std::fabs(raw);
            if (a > m_txRawPeak) m_txRawPeak = a;
            if (a >= 32767.0f)   ++m_txRawClips;
            ++m_txSamples;
        }

        // Pad, high-pass, ALC and look-ahead limiter (core/TxLeveler.h).
        const float out = m_leveler.process(raw);
        diagOutSumSq += out * out;

        m_micQueue.push(static_cast<int16_t>(std::lrint(out)));
    }

    m_alcGain    = m_leveler.gain();
    m_alcGainMin = m_leveler.gainMin();
    m_alcGainMax = m_leveler.gainMax();
    m_alcFrames  = static_cast<int>(m_leveler.frames());
    m_txOutPeak  = m_leveler.prePeak();     // after pad and ALC, before the limiter
    m_txSentPeak = m_leveler.outPeak();     // what actually goes to the vocoder
    m_txLimited  = static_cast<unsigned>(m_leveler.limited());

    if (diagCount > 0) {
        float rawRms = std::sqrt(diagRawSumSq / diagCount + 1.0f);
        float rawDbfs = 20.0f * std::log10(rawRms / 32768.0f);
        float outRms = std::sqrt(diagOutSumSq / diagCount + 1.0f);
        float outDbfs = 20.0f * std::log10(outRms / 32768.0f);

        // GUI VU meter feed -- every mic callback (about 40 ms), so the
        // dial tracks live speech. The meter shows the level that is sent to
        // the vocoder (after the ALC and limiter), not the raw mic level.
        // The slower log throttle is below.
        emit audioLevelUpdated(outDbfs, m_alcGain);

        static int diagSkip = 0;
        if (++diagSkip >= 50) {
            diagSkip = 0;
            std::ostringstream diag;
            diag << std::fixed << std::setprecision(1)
                 << "mic raw RMS=" << rawRms
                 << " (" << rawDbfs << " dBFS)"
                 << " ALC gain=" << m_alcGain << "x"
                 << " sent=" << outDbfs << " dBFS";
            LOG_INFO("TxSession", diag.str());
        }
    }
}

// ---------------------------------------------------------------------------
// prepareBeepOutput -- pick the beep device and format once, at connect, so
// a PTT press never has to enumerate the sound devices.
// ---------------------------------------------------------------------------
void TxSession::prepareBeepOutput()
{
    m_beepReady = false;

    const AudioPick pick = pickAudioDevice(QAudio::AudioOutput, m_audioOutput);
    if (pick.device.isNull()) {
        LOG_WARN("TxSession", "PTT beep skipped: no output device");
        return;
    }

    QAudioFormat fmt;
    fmt.setSampleRate(8000);
    fmt.setChannelCount(1);
    fmt.setSampleSize(16);
    fmt.setCodec("audio/pcm");
    fmt.setByteOrder(QAudioFormat::LittleEndian);
    fmt.setSampleType(QAudioFormat::SignedInt);
    if (!pick.device.isFormatSupported(fmt))
        fmt = pick.device.nearestFormat(fmt);
    if (fmt.sampleSize() != 16 || fmt.sampleType() != QAudioFormat::SignedInt) {
        LOG_WARN("TxSession", "PTT beep skipped: no 16-bit output format");
        return;
    }

    m_beepDevice = pick.device;
    m_beepFormat = fmt;
    m_beepReady  = true;
}

// ---------------------------------------------------------------------------
// playPttBeep
// ---------------------------------------------------------------------------
void TxSession::playPttBeep()
{
    // Non-blocking. Plays on the same output device as RX, through Qt, so it
    // works when a sound server (PipeWire/Pulse) owns the card. The output
    // object is kept until PTT ends (stopPtt) so the tone is never cut off.
    const auto t0 = std::chrono::steady_clock::now();
    m_beepOut.reset();
    m_beepBuf.close();

    if (!m_beepReady) return;   // the reason was logged by prepareBeepOutput()

    const QAudioFormat fmt = m_beepFormat;
    const int rate = fmt.sampleRate();
    const int ch   = fmt.channelCount();
    const int n    = rate * 80 / 1000;
    const int fade = rate * 5 / 1000;
    m_beepData.resize(n * ch * static_cast<int>(sizeof(int16_t)));
    int16_t* out = reinterpret_cast<int16_t*>(m_beepData.data());
    for (int i = 0; i < n; ++i) {
        double env = 1.0;
        if (i < fade)           env = static_cast<double>(i) / fade;
        else if (i >= n - fade) env = static_cast<double>(n - 1 - i) / fade;
        const int16_t s = static_cast<int16_t>(
            16000.0 * env * std::sin(2.0 * M_PI * 800.0 * i / rate));
        for (int c = 0; c < ch; ++c) *out++ = s;
    }

    m_beepBuf.setBuffer(&m_beepData);
    m_beepBuf.open(QIODevice::ReadOnly);
    m_beepOut = std::make_unique<QAudioOutput>(m_beepDevice, fmt, this);
    m_beepOut->start(&m_beepBuf);
    if (m_beepOut->error() != QAudio::NoError)
        LOG_WARN("TxSession", "PTT beep could not start, error " +
                 std::to_string(static_cast<int>(m_beepOut->error())));
    else
        LOG_INFO("TxSession", "PTT beep started in " + std::to_string(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0).count()) + " ms");
}

// ---------------------------------------------------------------------------
// startPtt
// ---------------------------------------------------------------------------
void TxSession::startPtt(ModeNetwork* network)
{
    if (!m_audioInput || !network || !m_framer) {
        LOG_WARN("TxSession", "startPtt(): not ready");
        return;
    }
    if (m_running.load() || m_starting) return;

    m_network   = network;
    m_framer->startStream();
    m_frameCtr  = 0;

    auto hdrFrame = m_framer->buildHeader();
    m_network->sendFrame(toQByteArray(hdrFrame));
    LOG_INFO("TxSession", "TX header sent");

    playPttBeep();

    // Mic capture begins shortly after, once the beep has played. A timer
    // (not a sleep) keeps the GUI responsive and lets the beep run.
    m_starting = true;
    QTimer::singleShot(120, this, &TxSession::beginCapture);
}

void TxSession::beginCapture()
{
    if (!m_starting) return;    // PTT was released during the beep
    m_starting = false;

    m_alcGainMin = 99.0f;       // the ALC summary is per over
    m_alcGainMax = 0.0f;
    m_alcFrames  = 0;
    {   // fresh filter, ALC and limiter state for each over
        std::lock_guard<std::mutex> lk(m_micMutex);
        m_leveler.reset(true);          // keeps the ALC gain from the last over
        m_alcGain = m_leveler.gain();
    }
    m_txRawPeak  = 0.0f;        // so are the level statistics
    m_txOutPeak  = 0.0f;
    m_txSentPeak = 0.0f;
    m_txRawClips = 0;
    m_txLimited  = 0;
    m_txSamples  = 0;
    m_running = true;
    { std::lock_guard<std::mutex> lk(m_micMutex); clearQueue(m_micQueue); }

    m_micDevice = m_audioInput->start();

    // The mic can fail to open (busy, unplugged). If the configured one
    // would not open, retry once on the system default.
    if ((!m_micDevice || m_audioInput->error() != QAudio::NoError)
        && !m_inputIsDefault) {
        LOG_WARN("TxSession", "microphone would not open, trying default");
        m_audioInput->stop();
        m_micDevice = nullptr;
        m_inputIsDefault = true;
        if (buildInput(pickAudioDevice(QAudio::AudioInput, QString()).device)) {
            emit audioNotice(
                tr("Microphone would not open - using system default"), false);
            m_micDevice = m_audioInput->start();
        }
    }
    if (!m_audioInput || !m_micDevice ||
        m_audioInput->error() != QAudio::NoError) {
        LOG_ERROR("TxSession", "microphone cannot be opened");
        emit audioNotice(
            tr("Microphone cannot be opened - device busy or unavailable"),
            true);
        if (m_audioInput) m_audioInput->stop();
        m_micDevice = nullptr;
        m_running = false;
        auto termFrame = m_framer->buildTerminator();
        m_network->sendFrame(toQByteArray(termFrame));
        m_network = nullptr;
        return;
    }
    connect(m_micDevice, &QIODevice::readyRead,
            this, &TxSession::onMicDataReady);

    LOG_INFO("TxSession", "mic capture started");

    m_encodeThread = std::thread(&TxSession::encodeLoop, this);

    emit stateChanged(true);
}

// ---------------------------------------------------------------------------
// stopPtt
// ---------------------------------------------------------------------------
void TxSession::stopPtt()
{
    if (m_starting) {
        // Released during the beep, before capture began: close the stream.
        m_starting = false;
        if (m_framer && m_network) {
            auto termFrame = m_framer->buildTerminator();
            m_network->sendFrame(toQByteArray(termFrame));
            LOG_INFO("TxSession", "PTT released during beep, terminator sent");
        }
        m_network = nullptr;
        m_beepOut.reset();
        m_beepBuf.close();
        return;
    }
    if (!m_running.load()) return;

    m_running = false;

    if (m_micDevice) {
        m_micDevice->disconnect();
        m_micDevice = nullptr;
    }
    if (m_audioInput)
        m_audioInput->stop();

    if (m_encodeThread.joinable())
        m_encodeThread.join();

    if (m_framer && m_network) {
        auto termFrame = m_framer->buildTerminator();
        m_network->sendFrame(toQByteArray(termFrame));
        LOG_INFO("TxSession",
                 "TX terminator sent");
    }

    m_network = nullptr;
    m_beepOut.reset();
    m_beepBuf.close();
    emit stateChanged(false);
}

// ---------------------------------------------------------------------------
// encodeLoop -- runs on m_encodeThread
// ---------------------------------------------------------------------------
void TxSession::encodeLoop()
{
    LOG_INFO("TxSession", "encode thread started");

    static constexpr std::size_t AMBE_SAMPLES  = 160;
    const std::size_t slotsPerPkt = m_framer->framesPerPacket();
    const std::size_t frameBytes  = m_framer->frameBytes();

    int16_t frame160[AMBE_SAMPLES];

    std::vector<uint8_t> ambeBuffer(slotsPerPkt * frameBytes, 0);
    std::size_t slotsFilled = 0;

    while (m_running.load()) {

        bool gotSamples = false;
        {
            std::lock_guard<std::mutex> lk(m_micMutex);
            if (m_micQueue.size() >= AMBE_SAMPLES) {
                for (std::size_t i = 0; i < AMBE_SAMPLES; ++i) {
                    frame160[i] = m_micQueue.front();
                    m_micQueue.pop();
                }
                gotSamples = true;
            }
        }

        if (!gotSamples) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }

        std::vector<uint8_t> encoded;
        if (!m_vocoder->encode(frame160,
                               static_cast<int>(AMBE_SAMPLES),
                               encoded)) {
            LOG_WARN("TxSession", "vocoder encode() returned false");
            continue;
        }
        if (encoded.empty()) continue;

        ::memcpy(&ambeBuffer[slotsFilled * frameBytes], encoded.data(),
                 std::min(encoded.size(), frameBytes));
        ++slotsFilled;

        if (slotsFilled == slotsPerPkt) {
            auto voiceFrame = m_framer->buildVoice(ambeBuffer.data(), m_frameCtr++);
            m_network->sendFrame(toQByteArray(voiceFrame));
            slotsFilled = 0;
        }
    }

    if (m_useAlc && m_alcFrames > 0) {
        std::ostringstream alc;
        alc << std::fixed << std::setprecision(3)
            << "ALC session summary: samples=" << m_alcFrames
            << " gain_min=" << m_alcGainMin
            << "x gain_max=" << m_alcGainMax
            << "x gain_final=" << m_alcGain
            << "x  (dB: min=" << (20.0f * std::log10(m_alcGainMin))
            << " max=" << (20.0f * std::log10(m_alcGainMax))
            << " final=" << (20.0f * std::log10(m_alcGain)) << ")"
            << "  net(raw->out) final="
            << (20.0f * std::log10(m_alcGain * kInputPad)) << " dB";
        LOG_INFO("TxSession", alc.str());
    }
    if (m_txSamples > 0) {
        auto db = [](float peak) {
            return peak > 0.0f ? 20.0f * std::log10(peak / 32768.0f) : -99.0f;
        };
        std::ostringstream lv;
        lv << std::fixed << std::setprecision(1)
           << "TX levels: samples=" << m_txSamples
           << " rawPeak=" << db(m_txRawPeak) << " dBFS rawClips=" << m_txRawClips
           << " outPeak(before limiter)=" << db(m_txOutPeak)
           << " dBFS limited=" << m_txLimited
           << " sentPeak=" << db(m_txSentPeak) << " dBFS";
        LOG_INFO("TxSession", lv.str());
    }
    LOG_INFO("TxSession", "encode thread exiting");
}

} // namespace PiDroid
