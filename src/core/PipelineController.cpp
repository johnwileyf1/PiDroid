// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/core/PipelineController.cpp

#include "core/PipelineController.h"
#include "core/TxSession.h"
#include "core/RxSession.h"
#include "core/DoHResolver.h"
#include "core/ModeNetwork.h"
#include "ysf/YsfModeNetwork.h"
#include "dmr/DmrNetwork.h"
#include "vocoder/VocoderProfile.h"
#include "app/Version.h"
#include "core/PlaybackBuffer.h"
#include "vocoder/AMBEVocoder.h"
#include "utils/Logger.h"
#include "utils/LogMacros.h"

#include "app/AppConfig.h"
#include <QHostAddress>
#include <QString>
#include <cstring>
#include <thread>
#include <chrono>

namespace PiDroid {

static constexpr int kDmrTxLimitMs = 120 * 1000;

// True when the vocoder is set up for DMR. The profile is applied only when
// the hardware is opened, so it describes the link that is running.
static bool vocoderIsDmr(AMBEVocoder* v)
{
    AMBEEngine* eng = v ? v->getEngine() : nullptr;
    return eng && std::strcmp(eng->profile().name, "DMR") == 0;
}

PipelineController::PipelineController(QObject* parent)
    : QObject(parent)
{
    m_vocoder = std::make_unique<AMBEVocoder>();

    AMBEEngine* engine = m_vocoder->getEngine();

    m_txSession = std::make_unique<TxSession>(m_vocoder.get(), this);
    m_rxSession = std::make_unique<RxSession>(this, engine);

    connect(m_txSession.get(), &TxSession::stateChanged,
            this, &PipelineController::txStateChanged);

    // Relay TX audio level (mic dBFS + ALC gain) up to the GUI for the
    // VU meter. Same pattern as the stateChanged relay above.
    connect(m_txSession.get(), &TxSession::audioLevelUpdated,
            this, &PipelineController::audioLevelUpdated);

    // Relay RX audio level (decoded PCM RMS dBFS) for the RX meter.
    connect(m_rxSession.get(), &RxSession::rxLevelUpdated,
            this, &PipelineController::rxLevelUpdated);

    // Audio device warnings/errors for the dashboard.
    connect(m_txSession.get(), &TxSession::audioNotice,
            this, &PipelineController::audioNotice);
    connect(m_rxSession.get(), &RxSession::audioNotice,
            this, &PipelineController::audioNotice);

    // DMR transmit time-out (plan decision 8): an over cannot run past this.
    m_txLimit = new QTimer(this);
    m_txLimit->setSingleShot(true);
    connect(m_txLimit, &QTimer::timeout, this, [this] {
        LOG_WARN("PipelineController", "transmit time-out, ending the over");
        emit audioNotice(tr("Transmit time-out (%1 s). Release PTT and key again.")
                         .arg(kDmrTxLimitMs / 1000), false);
        stopTxPtt();
    });

    LOG_INFO("PipelineController", "constructed");
}

PipelineController::~PipelineController()
{
    stop();
}

void PipelineController::start(const QString& callsign,
                               const QString& hostIn,
                               int            portIn)
{
    AppConfig& cfg = AppConfig::instance();
    // The mode is read here, at each link, so it can change between links.
    const bool dmr = cfg.mode() == Mode::Dmr;

    // YSF connects to the host chosen by the caller. DMR always goes to the
    // master from the settings (BrandMeister); the caller's host is not used.
    const QString host = dmr ? cfg.dmrHost() : hostIn;
    const int     port = dmr ? int(cfg.dmrPort()) : portIn;

    LOG_INFO("PipelineController",
             "start() callsign=" + callsign.toStdString() +
             " host=" + host.toStdString() +
             ":" + std::to_string(port) +
             " mode=" + cfg.modeName().toStdString());

    if (m_network) stop();

    if (dmr && (cfg.dmrId() == 0 || cfg.dmrPassword().isEmpty())) {
        const QString why =
            tr("DMR needs a DMR ID and password in the settings file.");
        LOG_ERROR("PipelineController", why.toStdString());
        emit statusMessage(why);
        emit audioNotice(why, true);
        return;
    }

    emit statusMessage(tr("Connecting..."));

    // The vocoder profile (rate words, gain, frame size) follows the mode. It
    // takes effect only when the hardware is opened, and stop() leaves the
    // vocoder open, so after a mode change close it first. open() below then
    // sends the new mode's reset, gain and rate words.
    if (m_vocoder->isOpen() && vocoderIsDmr(m_vocoder.get()) != dmr) {
        LOG_INFO("PipelineController",
                 std::string("mode changed, re-initializing vocoder for ") +
                 (dmr ? "DMR" : "YSF"));
        m_vocoder->close();
    }
    if (AMBEEngine* eng = m_vocoder->getEngine())
        eng->setProfile(dmr ? dmrProfile() : ysfProfile());

    if (AMBEVocoder* ambe = m_vocoder.get()) {
        if (!ambe->open()) {
            LOG_ERROR("PipelineController", "Failed to open AMBE vocoder");
            emit audioNotice(QString::fromStdString(ambe->lastError()), true);
            emit hardwareStatusChanged(false);
        } else {
            LOG_INFO("PipelineController", "AMBE vocoder opened successfully");
            emit hardwareStatusChanged(true);
        }
    }

    // Transmit is set up in both modes; TxSession picks the framer by mode.
    m_txSession->initialize(callsign, AppConfig::instance().audioInputDevice());
    // Settings are loaded by now, so the device chosen in Settings (or a
    // missing one) is handled here rather than at program start.
    m_rxSession->initializeAudio(AppConfig::instance().audioOutputDevice());
    // The received AMBE frame size comes from the vocoder profile (YSF: 7,
    // DMR: 9). The packet spacing only feeds the receive statistics.
    if (AMBEEngine* eng = m_vocoder->getEngine())
        m_rxSession->setFrameBytes(eng->profile().decodeAmbeBytes);
    m_rxSession->setPacketMs(dmr ? 60 : 100);
    m_rxSession->setGainDb(dmr ? cfg.dmrRxGainDb() : 0);
    {
        const PlaybackBuffer pb = dmr ? dmrPlayback(cfg.dmrRxBufferMs()) : ysfPlayback();
        m_rxSession->setPlayback(pb.jitterMs, pb.prerollMs, pb.refillMs);
    }
    m_rxSession->start();

    quint16 portU = static_cast<quint16>(port);

    // Replay of a recording (PIDROID_RX_REPLAY, see dmr/DmrNetwork.h): no
    // server is contacted, so there is no name to resolve.
    if (dmr && !qEnvironmentVariableIsEmpty("PIDROID_RX_REPLAY")) {
        LOG_INFO("PipelineController", "replay of a recording: no login, no name lookup");
        startNetwork(QStringLiteral("127.0.0.1"), portU, callsign);
        return;
    }

    // If host is already a valid IP address, connect directly.
    // If it is a hostname, resolve via DoH first.
    QHostAddress addr(host);
    if (!addr.isNull()) {
        LOG_INFO("PipelineController", "host is IP address, connecting directly");
        startNetwork(host, portU, callsign);
    } else {
        LOG_INFO("PipelineController", "host is hostname, resolving via DoH");
        emit statusMessage(tr("Resolving hostname..."));

        auto* resolver = new DoHResolver(this);

        connect(resolver, &DoHResolver::resolved,
                this, [this, portU, callsign, resolver]
                (const QHostAddress& address) {
            LOG_INFO("PipelineController",
                     "DoH resolved: " + address.toString().toStdString());
            resolver->deleteLater();
            startNetwork(address.toString(), portU, callsign);
        });

        connect(resolver, &DoHResolver::error,
                this, [this, resolver](const QString& message) {
            LOG_ERROR("PipelineController",
                      "DoH resolution failed: " + message.toStdString());
            resolver->deleteLater();
            emit statusMessage(tr("DNS resolution failed: ") + message);
        });

        resolver->resolve(host);
    }
}

void PipelineController::startNetwork(const QString& host,
                                      quint16        port,
                                      const QString& callsign)
{
    // Mode choice is made here.
    AppConfig& cfg = AppConfig::instance();
    const bool dmr = cfg.mode() == Mode::Dmr;
    // A recording is played instead of a live link (see dmr/DmrNetwork.h).
    const bool replay = dmr && !qEnvironmentVariableIsEmpty("PIDROID_RX_REPLAY");
    const QString replayText = tr("Replay of a recording (no transmit)");
    if (dmr) {
        auto net = std::make_unique<DmrNetwork>(this);
        net->setDmrId(cfg.dmrId());
        net->setPassword(cfg.dmrPassword());
        net->setTalkgroup(cfg.dmrTalkgroup());
        net->setDescription(QStringLiteral("PiDroid ") + QStringLiteral(PIDROID_VERSION));
        // Shown as a notice at the foot of the window (status messages only go
        // to the log pane, which is hidden unless "Show log" is on).
        connect(net.get(), &DmrNetwork::replayFinished, this, [this] {
            emit audioNotice(tr("Replay finished. Close the window, or Unlink."), false);
        });
        connect(net.get(), &DmrNetwork::loginFailed,
                this, [this](const QString& reason) {
            const QString msg = tr("DMR login failed: ") + reason;
            LOG_ERROR("PipelineController", msg.toStdString());
            emit statusMessage(msg);
            emit audioNotice(msg, true);
        });
        connect(net.get(), &DmrNetwork::talkerAlias,
                this, &PipelineController::talkerAlias);
        m_network = std::move(net);
        // Say "Connected" when the master first accepts the login, not before.
        // In a replay the first report means the recording has started.
        connect(m_network.get(), &ModeNetwork::connectionHealthChanged,
                this, [this, replay, replayText, seen = false](bool registered, int) mutable {
            if (registered && !seen) {
                seen = true;
                emit statusMessage(replay ? replayText : tr("Connected"));
            }
        });
    } else {
        m_network = std::make_unique<YsfModeNetwork>(this);
    }
    connect(m_network.get(), &ModeNetwork::streamStarted,
            m_rxSession.get(), &RxSession::streamStart);
    connect(m_network.get(), &ModeNetwork::streamEnded,
            m_rxSession.get(), &RxSession::streamEnd);
    connect(m_network.get(), &ModeNetwork::ambeFrameReceived,
            m_rxSession.get(), &RxSession::onAmbeFrameReceived);
    connect(m_network.get(), &ModeNetwork::ambeFrameConcealed,
            m_rxSession.get(), &RxSession::onAmbeFrameConcealed);
    connect(m_network.get(), &ModeNetwork::streamStarted,
            this, &PipelineController::rxStreamStarted);
    connect(m_network.get(), &ModeNetwork::streamEnded,
            this, &PipelineController::rxStreamEnded);

    // Relay call info (src/dst callsign, call mode) and
    // connection info (host/port/local port) up to the GUI. Both are
    // simple pass-through relays, same pattern as the session connects
    // above.
    connect(m_network.get(), &ModeNetwork::callInfoUpdated,
            this, &PipelineController::callInfoUpdated);
    connect(m_network.get(), &ModeNetwork::connectionInfo,
            this, &PipelineController::connectionInfo);
    connect(m_network.get(), &ModeNetwork::connectionHealthChanged,
            this, &PipelineController::connectionHealthChanged);

    m_network->start(host, port, callsign);

    if (replay)
        emit statusMessage(replayText);
    else
        emit statusMessage(dmr ? tr("Logging in...") : tr("Connected"));
    emit rxStateChanged(true);
}

void PipelineController::stop()
{
    if (!m_network) return;

    LOG_INFO("PipelineController", "stop()");

    m_txLimit->stop();
    m_txKeyed = false;
    m_txSession->stopPtt();
    m_txSession->shutdown();

    m_network->stop();
    m_network.reset();

    m_rxSession->stop();

    emit statusMessage(tr("Stopped"));
    emit rxStateChanged(false);
    emit txStateChanged(false);
}

void PipelineController::startTxPtt()
{
    // The mode cannot change while linked (switching unlinks first), so the
    // current mode is the mode of the link; it also holds before the next Link.
    const bool dmr = AppConfig::instance().mode() == Mode::Dmr;
    if (!m_network) {
        LOG_WARN("PipelineController", "startTxPtt(): not connected");
        return;
    }
    if (m_txKeyed)
        return;
    QString why;
    if (!m_network->canTransmit(why)) {
        LOG_WARN("PipelineController", "startTxPtt(): refused: " + why.toStdString());
        emit audioNotice(why, false);
        return;
    }
    if (dmr && AppConfig::instance().dmrTalkgroup() == 0) {
        const QString msg = tr("Pick a talkgroup (not 0) in the TG box to transmit.");
        LOG_WARN("PipelineController", "startTxPtt(): refused: no talkgroup");
        emit audioNotice(msg, false);
        return;
    }
    m_txKeyed = true;
    m_rxSession->stop();
    emit rxStateChanged(false);
    // Brief settle after RxSession stops so ALSA releases the output
    // device before the PTT beep opens it directly.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    m_txSession->startPtt(m_network.get());
    if (dmr)
        m_txLimit->start(kDmrTxLimitMs);
}

void PipelineController::stopTxPtt()
{
    if (!m_txKeyed)
        return;                         // nothing was keyed (refused, or already ended)
    m_txKeyed = false;
    m_txLimit->stop();
    m_txSession->stopPtt();
    if (m_rxSession && m_network) {
        m_rxSession->start();
        emit rxStateChanged(true);
    }
}

void PipelineController::setRxMuted(bool muted)
{
    if (m_rxSession)
        m_rxSession->setMuted(muted);
    LOG_INFO("PipelineController", muted ? "RX audio muted" : "RX audio unmuted");
}

} // namespace PiDroid
