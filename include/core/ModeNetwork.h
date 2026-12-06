// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/core/ModeNetwork.h
//
// ModeNetwork -- what the rest of PiDroid needs from a digital-voice network
// link, whichever mode it speaks. PipelineController and TxSession talk to
// this, never to YSFNetwork directly. YsfModeNetwork (YSF) is the only
// implementation so far; the DMR (Rewind) one comes in a later phase.
//
// Signals carry the same data YSFNetwork has always emitted. An AMBE frame is
// a QByteArray, so it can be 7 bytes (YSF) or 9 bytes (DMR) without change.

#pragma once

#include <QObject>
#include <QString>
#include <QByteArray>
#include <cstdint>

namespace PiDroid {

class ModeNetwork : public QObject
{
    Q_OBJECT

public:
    explicit ModeNetwork(QObject* parent = nullptr) : QObject(parent) {}
    ~ModeNetwork() override = default;

    // Connect to the reflector/master and begin keepalives.
    virtual void start(const QString& host,
                       quint16        port,
                       const QString& callsign) = 0;

    virtual void stop() = 0;

    // Send one pre-built mode frame (YSF: a 155-byte YSFD frame; DMR: the
    // Rewind type then the payload, see dmr/DmrModeFramer.h). May be called
    // from the transmit thread.
    virtual void sendFrame(const QByteArray& frame) = 0;

    // True if a transmission may start now. If not, `why` says so in words
    // for the person. YSF always says yes; DMR says no until the login is
    // accepted and while another station's call is open.
    virtual bool canTransmit(QString& why) const { Q_UNUSED(why); return true; }

signals:
    void streamStarted(const QString& sourceCallsign);
    void streamEnded(const QString& sourceCallsign);

    // One received AMBE voice frame (YSF 7 bytes, DMR 9 bytes).
    void ambeFrameReceived(const QByteArray& ambeFrame);

    // A voice frame (20 ms) never arrived (a lost network packet). Keeps the
    // audio timeline whole so one lost packet does not eat the playback
    // cushion. Four ways to fill it, by the two arguments:
    //   repeat = last good frame, plc false: the repeat is decoded and played
    //   repeat empty,             plc false: 20 ms of silence
    //   repeat = last good frame, plc true:  the frame is sent to the decoder,
    //            its audio is thrown away and the audio is made from the speech
    //            just played (this disturbs the decoder, see
    //            DmrNetwork.h)
    //   repeat empty,             plc true:  the audio is made from the speech
    //            just played and the decoder is left alone (RxSession,
    //            PitchConcealer)
    // Only DMR emits this for now; it is not counted as a received packet.
    void ambeFrameConcealed(const QByteArray& repeat, bool plc);

    // A header arrived. callMode: YSF 0x00 = Group, 0x03 = Individual.
    void callInfoUpdated(const QString& src,
                         const QString& dst,
                         uint8_t        callMode);

    // Fired once after a successful bind in start().
    void connectionInfo(const QString& host,
                        quint16        port,
                        quint16        localPort);

    // Fired when registration first succeeds and on every keepalive tick.
    void connectionHealthChanged(bool registered, int staleSeconds);
};

} // namespace PiDroid
