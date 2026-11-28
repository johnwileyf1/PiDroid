// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/core/PipelineController.cpp

#include "core/PipelineController.h"
#include "core/TxSession.h"
#include "core/RxSession.h"
#include "core/DoHResolver.h"
#include "ysf/YSFNetwork.h"
#include "vocoder/AMBEVocoder.h"
#include "utils/Logger.h"
#include "utils/LogMacros.h"

#include "app/AppConfig.h"
#include <QHostAddress>
#include <QString>
#include <thread>
#include <chrono>

namespace PiDroid {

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

    LOG_INFO("PipelineController", "constructed");
}

PipelineController::~PipelineController()
{
    stop();
}

void PipelineController::start(const QString& callsign,
                               const QString& host,
                               int            port)
{
    LOG_INFO("PipelineController",
             "start() callsign=" + callsign.toStdString() +
             " host=" + host.toStdString() +
             ":" + std::to_string(port));

    if (m_ysfNetwork) stop();

    emit statusMessage(tr("Connecting..."));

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

    m_txSession->initialize(callsign, AppConfig::instance().audioInputDevice());
    // Settings are loaded by now, so the device chosen in Settings (or a
    // missing one) is handled here rather than at program start.
    m_rxSession->initializeAudio(AppConfig::instance().audioOutputDevice());
    m_rxSession->start();

    quint16 portU = static_cast<quint16>(port);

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
    m_ysfNetwork = std::make_unique<YSFNetwork>(this);
    connect(m_ysfNetwork.get(), &YSFNetwork::streamStarted,
            m_rxSession.get(), &RxSession::streamStart);
    connect(m_ysfNetwork.get(), &YSFNetwork::streamEnded,
            m_rxSession.get(), &RxSession::streamEnd);
    connect(m_ysfNetwork.get(), &YSFNetwork::ambeFrameReceived,
            m_rxSession.get(), &RxSession::onAmbeFrameReceived);
    connect(m_ysfNetwork.get(), &YSFNetwork::streamStarted,
            this, &PipelineController::rxStreamStarted);
    connect(m_ysfNetwork.get(), &YSFNetwork::streamEnded,
            this, &PipelineController::rxStreamEnded);

    // Relay call info (src/dst callsign, call mode) and
    // connection info (host/port/local port) up to the GUI. Both are
    // simple pass-through relays, same pattern as the session connects
    // above.
    connect(m_ysfNetwork.get(), &YSFNetwork::callInfoUpdated,
            this, &PipelineController::callInfoUpdated);
    connect(m_ysfNetwork.get(), &YSFNetwork::connectionInfo,
            this, &PipelineController::connectionInfo);
    connect(m_ysfNetwork.get(), &YSFNetwork::connectionHealthChanged,
            this, &PipelineController::connectionHealthChanged);

    m_ysfNetwork->start(host, port, callsign);

    emit statusMessage(tr("Connected"));
    emit rxStateChanged(true);
}

void PipelineController::stop()
{
    if (!m_ysfNetwork) return;

    LOG_INFO("PipelineController", "stop()");

    m_txSession->stopPtt();
    m_txSession->shutdown();

    m_ysfNetwork->stop();
    m_ysfNetwork.reset();

    m_rxSession->stop();

    emit statusMessage(tr("Stopped"));
    emit rxStateChanged(false);
    emit txStateChanged(false);
}

void PipelineController::startTxPtt()
{
    if (!m_ysfNetwork) {
        LOG_WARN("PipelineController", "startTxPtt(): not connected");
        return;
    }
    m_rxSession->stop();
    emit rxStateChanged(false);
    // Brief settle after RxSession stops so ALSA releases the output
    // device before the PTT beep opens it directly.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    m_txSession->startPtt(m_ysfNetwork.get());
}

void PipelineController::stopTxPtt()
{
    m_txSession->stopPtt();
    if (m_rxSession && m_ysfNetwork) {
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
