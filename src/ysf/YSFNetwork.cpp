// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/ysf/YSFNetwork.cpp

#include "ysf/YSFNetwork.h"
#include "ysf/YSFDefines.h"
#include "ysf/YSFUtils.h"
#include "utils/Logger.h"
#include "utils/LogMacros.h"

#include <QAbstractSocket>
#include <cstring>
#include "ysf/YSFFICH.h"

// ---------------------------------------------------------------------------
// Protocol notes:
//
// RX FRAMES — 155-byte "YSFD":
//   Bytes  0..3    "YSFD"
//   Bytes  4..13   Source callsign (10)
//   Bytes 14..23   Gateway callsign (10)
//   Bytes 24..33   Destination (10)
//   Byte      34   TX counter
//   Bytes 35..154  120-byte YSF frame body
//
// YSF frame body:
//   Bytes  0..4    Sync (5)
//   Bytes  5..29   FICH (25)
//   Bytes 30..119  5 x 18-byte DV slots (90 bytes)
//
// Each 18-byte DV slot: 5 bytes DCH + 13 bytes VCH.
// VCH bits 40-143 carry the 104 interleaved AMBE bits.
//
// In YSF VD Mode 2, each of the 5 DV slots carries a DIFFERENT 20ms AMBE frame.
// Each slot is decoded separately, in order.
// One YSFD packet = 5 slots = 100ms of audio.
//
// Iterate all 5 slots and queue 7 bytes per slot = 35 bytes
// per packet. The decode thread processes one 7-byte frame every 20ms,
// producing continuous audio across the full 100ms window.
// ---------------------------------------------------------------------------

namespace {

// Extract a space-padded 10-byte callsign field and trim trailing spaces.
std::string extractCallsign(const uint8_t* buf, int offset)
{
    char tmp[11] = {0};
    std::memcpy(tmp, buf + offset, 10);
    std::string s(tmp, 10);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

} // namespace

namespace PiDroid {

YSFNetwork::YSFNetwork(QObject* parent)
    : QObject(parent)
    , socket_(new QUdpSocket(this))
{
    connect(socket_, &QUdpSocket::readyRead,
            this, &YSFNetwork::onReadyRead);

    keepaliveTimer_.setInterval(5000);
    connect(&keepaliveTimer_, &QTimer::timeout,
            this, &YSFNetwork::sendKeepaliveFrame);

    LOG_INFO("YSFNetwork", "constructed");
}

YSFNetwork::~YSFNetwork()
{
    stop();
}

void YSFNetwork::start(const QString& host,
                       quint16        port,
                       const QString& callsign)
{
    remoteAddr_ = QHostAddress(host);
    remotePort_ = port;
    callsign_   = callsign;

    if (socket_->state() != QAbstractSocket::BoundState) {
        if (!socket_->bind(QHostAddress::AnyIPv4, 0,
                           QUdpSocket::ShareAddress |
                           QUdpSocket::ReuseAddressHint)) {
            LOG_ERROR("YSFNetwork", "bind() failed: " +
                      socket_->errorString().toStdString());
            return;
        }
    }

    quint16 localPort = socket_->localPort();

    LOG_INFO("YSFNetwork", "listening on port " +
             std::to_string(localPort) +
             " -> " + host.toStdString() +
             ":" + std::to_string(port) +
             " callsign=" + callsign.toStdString());

    emit connectionInfo(host, port, localPort);

    registered_ = false;
    lastAckTimer_.invalidate();

    sendRegisterFrame();
    keepaliveTimer_.start();
}

void YSFNetwork::stop()
{
    if (!socket_ || !socket_->isOpen()) return;
    keepaliveTimer_.stop();
    if (socket_) socket_->close();
    LOG_INFO("YSFNetwork", "stopped");
}

void YSFNetwork::sendFrame(const QByteArray& frame)
{
    if (!socket_ || remotePort_ == 0) return;
    qint64 sent = socket_->writeDatagram(frame, remoteAddr_, remotePort_);

    LOG_DEBUG("YSFNetwork", "TX " + std::to_string(sent) + " bytes to " +
              remoteAddr_.toString().toStdString() +
              ":" + std::to_string(remotePort_));
}

// ---------------------------------------------------------------------------
// sendYSFPFrame — shared body for keepalive and register frames.
// Both are identical 14-byte YSFP packets containing the callsign.
// ---------------------------------------------------------------------------
void YSFNetwork::sendYSFPFrame()
{
    if (!socket_ || remotePort_ == 0) return;

    QByteArray frame(14, ' ');
    frame[0] = 'Y'; frame[1] = 'S'; frame[2] = 'F'; frame[3] = 'P';

    QByteArray cs = callsign_.toUpper().toLatin1();
    cs.truncate(10);
    while (cs.size() < 10) cs.append(' ');
    for (int i = 0; i < 10; ++i)
        frame[4 + i] = cs[i];

    socket_->writeDatagram(frame, remoteAddr_, remotePort_);
}

void YSFNetwork::sendKeepaliveFrame()
{
    sendYSFPFrame();
    LOG_DEBUG("YSFNetwork", "TX keepalive");

    int staleSeconds = lastAckTimer_.isValid()
                        ? static_cast<int>(lastAckTimer_.elapsed() / 1000)
                        : -1;
    emit connectionHealthChanged(registered_, staleSeconds);
}

void YSFNetwork::sendRegisterFrame()
{
    sendYSFPFrame();
    LOG_INFO("YSFNetwork", "TX register frame (YSFP) to " +
             remoteAddr_.toString().toStdString() +
             ":" + std::to_string(remotePort_));
}

void YSFNetwork::onReadyRead()
{
    while (socket_ && socket_->hasPendingDatagrams()) {

        QByteArray datagram;
        datagram.resize(int(socket_->pendingDatagramSize()));
        QHostAddress from;
        quint16 fromPort = 0;
        socket_->readDatagram(datagram.data(), datagram.size(),
                              &from, &fromPort);

        const int len = datagram.size();
        const uint8_t* buf =
            reinterpret_cast<const uint8_t*>(datagram.constData());

        // 14-byte YSFP keepalive ACK
        if (len == 14) {
            const bool wasRegistered = registered_;
            registered_ = true;
            lastAckTimer_.restart();
            LOG_DEBUG("YSFNetwork", "RX keepalive ACK");
            if (!wasRegistered) {
                LOG_INFO("YSFNetwork", "registered: first ACK from " +
                         from.toString().toStdString() + ":" +
                         std::to_string(fromPort));
                emit connectionHealthChanged(registered_, 0);
            }
            continue;
        }

        // 155-byte YSFD frame
        if (len == 155 &&
            buf[0] == 'Y' && buf[1] == 'S' &&
            buf[2] == 'F' && buf[3] == 'D') {

            const uint8_t* ysfFrame = buf + 35;

            // Verify sync
            if (std::memcmp(ysfFrame, YSF_SYNC_BYTES,
                            YSF_SYNC_LENGTH_BYTES) != 0) {
                LOG_DEBUG("YSFNetwork", "RX YSFD: sync mismatch, skipping");
                continue;
            }

            // Decode FICH
            CYSFFICH fich;
            bool fichOk = fich.decode(ysfFrame);
            uint8_t fi = fich.getFI();
            uint8_t dt = fich.getDT();

            // Extract source callsign from envelope (bytes 4..13)
            std::string src = extractCallsign(buf, 4);

            if (!fichOk) {
                LOG_DEBUG("YSFNetwork", "RX YSFD: FICH decode failed");
                continue;
            }

            // Only handle VD Mode 2 (DT=2)
            if (dt != YSF_DT_VD_MODE2) {
                LOG_DEBUG("YSFNetwork", "RX YSFD: DT=" +
                          std::to_string(dt) + " not VD mode 2, skipping");
                continue;
            }

            if (fi == YSF_FI_HEADER) {
                // Destination/target callsign lives at bytes 24..33 of the
                // envelope (see file header comment). Extracted here only
                // for header frames -- terminator/communications frames
                // don't need it re-emitted every packet.
                std::string dst = extractCallsign(buf, 24);
                uint8_t callMode    = fich.getCM();

                LOG_INFO("YSFNetwork", "RX header from " + src +
                         " to " + dst);

                emit streamStarted(QString::fromStdString(src));
                emit callInfoUpdated(QString::fromStdString(src),
                                     QString::fromStdString(dst),
                                     callMode);
                continue;
            }

            if (fi == YSF_FI_TERMINATOR) {
                LOG_INFO("YSFNetwork", "RX terminator from " + src);
                emit streamEnded(QString::fromStdString(src));
                continue;
            }

            // FI == YSF_FI_COMMUNICATIONS
            //
            // DV slots start after sync (5) + FICH (25) = 30 bytes into
            // the YSF frame body. Each slot is 18 bytes (5 DCH + 13 VCH).
            //
            // Iterate all 5 slots and emit each as a separate 7-byte AMBE frame.
            // Each slot holds a different 20ms frame, so the 5 frames together are
            // 100ms of audio per packet,
            // keeping the decode pipeline running at 20ms cadence.
            const uint8_t* dvData = ysfFrame +
                                    YSF_SYNC_LENGTH_BYTES +
                                    YSF_FICH_LENGTH_BYTES;

            for (int slot = 0; slot < 5; ++slot) {
                uint8_t slotData[18];
                std::memcpy(slotData, dvData + (slot * 18), 18);

                uint8_t ambe[7] = {0};
                YSFUtils::DecodeVD2Vch(slotData, ambe);
                emit ambeFrameReceived(QByteArray(reinterpret_cast<const char*>(ambe), 7));
            }

            continue;
        }

        LOG_DEBUG("YSFNetwork", "RX unhandled (" +
                  std::to_string(len) + " bytes)");
    }
}

} // namespace PiDroid
