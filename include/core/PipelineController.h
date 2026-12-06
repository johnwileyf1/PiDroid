// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
#include <QObject>
#include <QTimer>
#include <memory>
#include "vocoder/AMBEVocoder.h"

namespace PiDroid {

class TxSession;
class RxSession;
class ModeNetwork;

class PipelineController : public QObject
{
    Q_OBJECT
public:
    explicit PipelineController(QObject* parent = nullptr);
    ~PipelineController() override;
    void start(const QString& callsign, const QString& host, int port);
    void stop();
    void startTxPtt();
    void stopTxPtt();
    void setRxMuted(bool muted);
signals:
    void statusMessage(const QString& msg);
    void txStateChanged(bool active);
    void rxStateChanged(bool active);

    // Relayed from the mode network: a station's transmission begins / ends.
    void rxStreamStarted(const QString& src);
    void rxStreamEnded();

    // Relayed from the mode network -- fired on each received header frame.
    void callInfoUpdated(const QString& src,
                         const QString& dst,
                         uint8_t        callMode);

    // DMR only: the talker alias (callsign and first name) of the current
    // speaker. It can arrive just before the call's header, or during the call.
    void talkerAlias(const QString& text);

    // Relayed from the mode network -- fired once after successful connect.
    void connectionInfo(const QString& host,
                        quint16        port,
                        quint16        localPort);

    // Relayed from the mode network -- fired once registration is first
    // confirmed and again on every keepalive tick thereafter.
    void connectionHealthChanged(bool registered, int staleSeconds);

    // Relayed from TxSession -- fired periodically during TX for the
    // GUI VU meter (raw mic dBFS + current ALC gain).
    void audioLevelUpdated(float rawRmsDbfs, float alcGain);

    // Relayed from RxSession -- RMS dBFS of each decoded 20 ms audio
    // frame, for the RX side of the GUI level meter.
    void rxLevelUpdated(float rmsDbfs);

    // Emitted directly by PipelineController based on the AMBE vocoder's
    // open() result in start() -- no AMBEEngine/AMBEVocoder changes needed.
    void hardwareStatusChanged(bool connected);

    // Audio device problems relayed from RxSession and TxSession.
    // isError=false: warning (fell back to system default);
    // true: audio cannot be used.
    void audioNotice(const QString& text, bool isError);

private:
    void startNetwork(const QString& host, quint16 port,
                      const QString& callsign);

    std::unique_ptr<AMBEVocoder> m_vocoder;
    std::unique_ptr<TxSession>   m_txSession;
    std::unique_ptr<RxSession>   m_rxSession;
    std::unique_ptr<ModeNetwork> m_network;

    // PTT state. m_txKeyed is true from an accepted key-up to its release, so
    // a refused key-up (busy channel, not logged in) leaves the receiver alone.
    // DMR has a transmit time-out: m_txLimit ends an over that runs too long.
    bool    m_txKeyed = false;
    QTimer* m_txLimit = nullptr;
};

} // namespace PiDroid
