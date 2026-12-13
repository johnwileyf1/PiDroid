// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/dmr/DmrNetwork.h
//
// DmrNetwork -- the DMR implementation of ModeNetwork: a BrandMeister Open DMR
// Terminal (Rewind) connection. It does login, keepalive, the optional
// talkgroup subscription, the receive path and transmit. sendFrame() takes the
// frames DmrModeFramer builds (Rewind type + payload), adds the Rewind header
// and the real-time sequence number, and sends them; a voice header goes out
// three times, as the server sends it to us.
//
// All the protocol logic lives in RewindSession (login) and DmrRxDecoder
// (voice), both free of Qt and tested on their own. This class only owns the
// UDP socket and a 50 ms timer, feeds datagrams from the server address to
// them, and turns what they produce into ModeNetwork signals:
//   call start  -> streamStarted(src), then callInfoUpdated(src, dst, mode)
//   voice       -> ambeFrameReceived(9 bytes), 3 per 60 ms
//   call end    -> streamEnded(src)
//   talker alias-> talkerAlias(text)   (DMR only; not part of ModeNetwork)
// src and dst are DMR IDs as decimal text for now (a name lookup comes later).
// callMode: 0x00 group call, 0x03 private call, as in YSF.
//
// Failure handling:
//   - no answer, silence or a server CLOSE: log in again after retryMs;
//   - wrong password: stop, emit loginFailed(), never retry by itself
//     (repeated bad logins can get an account blocked).
//
// The password is kept in memory and never logged. `host` must be an IP
// address for now (the caller resolves names, as it does for YSF).
//
// Recording and replay, for testing:
//   PIDROID_RX_RECORD=1       every datagram the server sends is also written
//                             to <logs>/rxrec/rx_<date>_<time>.pcap
//                             (core/RewindCapture.h, core/RxRecordPath.h).
//   PIDROID_RX_REPLAY=<file>  no login, and nothing is sent to the server: the
//                             server packets in the capture file (one written
//                             here, or by probes/net_capture.sh) are fed to
//                             the receive path with their original timing,
//                             starting 1 s after start(). The same calls, with
//                             the same lost packets, can then be heard again
//                             with another setting. Transmit is refused.
//                             The link is reported as up from the first timer
//                             tick, not from inside start() (the window
//                             arms its "no reply" timer only after start()
//                             returns). replayFinished() is emitted
//                             3 s after the last packet.
//   PIDROID_RX_REPLAY_DROP=<percent>  (0 to 60) also throws away that share of
//                             the audio packets of the replay, the same ones
//                             on every run, to hear a clean recording at a
//                             chosen loss.
//   PIDROID_RX_REPLAY_SECONDS=<n>     plays only the first n seconds of the file.
// These let one recording be played with several settings.

#pragma once

#include "core/ModeNetwork.h"
#include "core/RewindCapture.h"
#include "dmr/DmrRxDecoder.h"
#include "dmr/RewindSession.h"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QString>
#include <QTimer>
#include <QUdpSocket>

#include <memory>
#include <set>
#include <vector>

namespace PiDroid {

class DmrNetwork : public ModeNetwork
{
    Q_OBJECT

public:
    explicit DmrNetwork(QObject* parent = nullptr);
    ~DmrNetwork() override;

    // Settings: call before start().
    void setDmrId(quint32 id)               { dmrId_ = id; }
    void setPassword(const QString& pw)     { password_ = pw; }
    void setTalkgroup(quint32 tg)           { talkgroup_ = tg; }   // 0 = listen only
    void setDescription(const QString& d)   { description_ = d; }  // "PiDroid 3.0.2"
    // Defaults 5000, 5000, 15000, 10000. Shorter values are for tests.
    void setTimings(quint32 keepAliveMs, quint32 loginTimeoutMs,
                    quint32 silenceMs, quint32 retryMs);

    // ModeNetwork. The callsign argument is not used: a terminal logs in by DMR ID.
    void start(const QString& host, quint16 port, const QString& callsign) override;
    void stop() override;
    void sendFrame(const QByteArray& frame) override;
    bool canTransmit(QString& why) const override;

signals:
    // The server refused the password. No retry will be made.
    void loginFailed(const QString& reason);

    // The talker alias (name text) the current speaker is sending.
    void talkerAlias(const QString& text);

    // A replay (PIDROID_RX_REPLAY) has played its last packet.
    void replayFinished();

private slots:
    void onReadyRead();
    void onTick();
    void onReplayTick();

private:
    quint64 now() const { return quint64(clock_.elapsed()); }
    void flush();        // send what the session has queued
    void checkState();   // report connect / failure changes once
    void dispatchRx();   // turn queued decoder events into signals
    void endRxCall();    // end a call in progress (if any) and forget the decoder state
    void sendTx(const QByteArray& frame);               // owner thread only
    void startReplay(const QString& path, quint16 port); // PIDROID_RX_REPLAY
    void logUnhandled(uint16_t type, const uint8_t* payload, std::size_t len);

    QUdpSocket*  socket_;
    QTimer       tick_;
    QElapsedTimer clock_;
    std::unique_ptr<RewindSession> session_;
    DmrRxDecoder rx_;

    QHostAddress remoteAddr_;
    quint16      remotePort_ = 0;

    quint32 dmrId_ = 0;
    QString password_;
    quint32 talkgroup_ = 0;
    QString description_ = QStringLiteral("PiDroid");
    quint32 keepAliveMs_ = 5000;
    quint32 loginTimeoutMs_ = 5000;
    quint32 silenceMs_ = 15000;
    quint32 retryMs_ = 10000;

    // Transmit. rtSeq_ is the real-time packet counter (separate from the
    // routine one in RewindSession); it restarts at every login.
    uint32_t rtSeq_ = 0;
    unsigned txVoicePackets_ = 0;   // voice packets sent in the current over
    unsigned txDropped_ = 0;        // frames refused because the link is not up
    bool     txOpen_ = false;       // header sent, terminator not yet

    // The call the server is sending us now (false when idle).
    bool    rxBusy_ = false;
    QString rxSrc_;

    std::set<uint16_t> loggedUnhandled_;   // packet types already logged at INFO

    unsigned callFrames_ = 0;   // voice frames passed on in the current call
    unsigned callLost_   = 0;   // packets the server skipped in the current call

    // Loss concealment. A lost audio packet is 3 frames (60 ms). Without a
    // fill, every lost packet shortens the audio and drains the playback
    // cushion, so a few losses cause an underrun. Pitch continuation: RxSession
    // makes the audio from the speech just played and nothing is sent to the
    // decoder for the lost frames (AMBE+2 sends gain and spectrum as changes
    // from the previous frame, so feeding the decoder repeats moves it wrongly).
    // Only a hole in the audio of the call in progress is filled (Gap event
    // with audioGap). Lost header copies or a lost terminator between two
    // calls are not audio and are not filled.
    bool     haveLast_    = false;       // a good frame has been seen in this call
    unsigned callFilled_  = 0;           // frames filled in the current call

    // Recording of what the server sends, and replay of such a recording.
    RewindCapture::Writer cap_;
    bool        replay_ = false;
    bool        replayDone_ = false;
    bool        replayUp_ = false;      // "link is up" has been reported (first tick)
    QTimer      replayTimer_;
    std::vector<RewindCapture::Datagram> replayPk_;
    std::size_t replayNext_ = 0;
    double      replayT0_ = 0.0;        // time stamp of the first packet in the file
    quint64     replayStartMs_ = 0;     // clock_ time at which the first packet is fed
    quint64     replayEndMs_ = 0;       // clock_ time at which the last packet was fed
    unsigned    replayFed_ = 0;         // packets given to the decoder
    unsigned    replayDropped_ = 0;     // audio packets thrown away on purpose
    int         replayDropPct_ = 0;
    uint32_t    replayRng_ = 1;

    bool    wasConnected_ = false;
    bool    failureSeen_ = false;
    bool    noRetry_ = false;
    bool    everConnected_ = false;   // a login was accepted earlier in this session
    int     refusalsInARow_ = 0;      // refusals since the last accepted login
    quint64 retryAt_ = 0;
    quint64 lastHealthMs_ = 0;
};

} // namespace PiDroid
