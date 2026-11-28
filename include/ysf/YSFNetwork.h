// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

// include/ysf/YSFNetwork.h

#include <QObject>
#include <QString>
#include <QByteArray>
#include <QHostAddress>
#include <QUdpSocket>
#include <QTimer>
#include <QElapsedTimer>

namespace PiDroid {

class YSFNetwork : public QObject
{
    Q_OBJECT

public:
    explicit YSFNetwork(QObject* parent = nullptr);
    ~YSFNetwork();

    // Connect to reflector and start keepalive timer.
    void start(const QString& host,
               quint16        port,
               const QString& callsign);

    void stop();

    // Send a pre-built 155-byte YSFD voice frame to the reflector.
    void sendFrame(const QByteArray& frame);

signals:
    void streamStarted(const QString& sourceCallsign);
    void streamEnded(const QString& sourceCallsign);
    void ambeFrameReceived(const QByteArray& ambe7bytes);

    // Fired alongside streamStarted whenever a header frame is received.
    // src/dst are space-trimmed callsigns extracted from the YSFD envelope.
    // callMode: 0x00 = Group, 0x03 = Individual (see YSF_CM_* in YSFDefines.h)
    void callInfoUpdated(const QString& src,
                         const QString& dst,
                         uint8_t        callMode);

    // Fired once after a successful bind() in start(), so the GUI can
    // display the active reflector host/port and the local UDP port
    // the socket is actually listening on.
    void connectionInfo(const QString& host,
                        quint16        port,
                        quint16        localPort);

    // Fired whenever registration/keepalive health changes: once when
    // the first ACK is received after start() (registered flips to
    // true), and again on every keepalive tick thereafter so the GUI
    // can show how long it's been since the reflector last responded.
    // registered: true once any YSFP ACK has been received this session.
    // staleSeconds: seconds since the last ACK; 0 right after a fresh ACK.
    void connectionHealthChanged(bool registered, int staleSeconds);

private slots:
    void sendKeepaliveFrame();
    void onReadyRead();

private:
    void sendRegisterFrame();
    void sendYSFPFrame();      // shared body for keepalive and register

    QUdpSocket*  socket_     = nullptr;
    QHostAddress remoteAddr_;
    quint16      remotePort_ = 0;

    QString      callsign_;

    QTimer       keepaliveTimer_;

    bool          registered_ = false;
    QElapsedTimer lastAckTimer_;
};

} // namespace PiDroid
