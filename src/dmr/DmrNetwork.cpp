// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/dmr/DmrNetwork.cpp

#include "dmr/DmrNetwork.h"
#include "dmr/LoginRetryPolicy.h"
#include "dmr/DmrModeFramer.h"
#include "core/RxRecordPath.h"
#include "utils/Logger.h"
#include "utils/LogMacros.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QEvent>
#include <QMetaObject>
#include <QThread>

#include <cstdio>
#include <cstring>
#include <map>

namespace PiDroid {

static constexpr uint32_t kMaxFillPackets = 50;   // longer gaps (3 s) are not filled

namespace {

// True when two addresses are the same IPv4 host (an IPv4-mapped IPv6 address
// counts), otherwise plain equality.
bool sameHost(const QHostAddress& a, const QHostAddress& b)
{
    bool okA = false, okB = false;
    const quint32 a4 = a.toIPv4Address(&okA);
    const quint32 b4 = b.toIPv4Address(&okB);
    if (okA && okB) return a4 == b4;
    return a == b;
}

} // namespace

DmrNetwork::DmrNetwork(QObject* parent)
    : ModeNetwork(parent)
    , socket_(new QUdpSocket(this))
{
    connect(socket_, &QUdpSocket::readyRead, this, &DmrNetwork::onReadyRead);
    tick_.setInterval(50);
    connect(&tick_, &QTimer::timeout, this, &DmrNetwork::onTick);
    replayTimer_.setInterval(5);
    replayTimer_.setTimerType(Qt::PreciseTimer);
    connect(&replayTimer_, &QTimer::timeout, this, &DmrNetwork::onReplayTick);
    LOG_INFO("DmrNetwork", "constructed");
}

DmrNetwork::~DmrNetwork()
{
    stop();
}

void DmrNetwork::setTimings(quint32 keepAliveMs, quint32 loginTimeoutMs,
                            quint32 silenceMs, quint32 retryMs)
{
    keepAliveMs_    = keepAliveMs;
    loginTimeoutMs_ = loginTimeoutMs;
    silenceMs_      = silenceMs;
    retryMs_        = retryMs;
}

void DmrNetwork::start(const QString& host, quint16 port, const QString& /*callsign*/)
{
    stop();   // a clean restart if start() is called twice

    {   // replay of a recording instead of a live link (see DmrNetwork.h)
        const QByteArray file = qgetenv("PIDROID_RX_REPLAY");
        if (!file.isEmpty()) {
            startReplay(QString::fromLocal8Bit(file), port);
            return;
        }
    }

    remoteAddr_ = QHostAddress(host);
    remotePort_ = port;
    if (remoteAddr_.isNull() || remotePort_ == 0) {
        LOG_ERROR("DmrNetwork", "start(): host must be an IP address and port non-zero: " +
                  host.toStdString() + ":" + std::to_string(port));
        remotePort_ = 0;
        emit connectionHealthChanged(false, -1);
        return;
    }

    if (!socket_->bind(QHostAddress(QHostAddress::AnyIPv4), quint16(0),
                       QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        LOG_ERROR("DmrNetwork", "bind() failed: " + socket_->errorString().toStdString());
        emit connectionHealthChanged(false, -1);
        return;
    }

    RewindSession::Config c;
    c.dmrId          = dmrId_;
    c.password       = password_.toUtf8().toStdString();
    c.description    = description_.toUtf8().toStdString();
    c.talkgroup      = talkgroup_;
    c.keepAliveMs    = keepAliveMs_;
    c.loginTimeoutMs = loginTimeoutMs_;
    c.silenceMs      = silenceMs_;

    // SHA-256 comes from Qt; RewindSession stays free of Qt.
    auto digest = [](const uint8_t* data, std::size_t len, uint8_t* out) {
        const QByteArray h = QCryptographicHash::hash(
            QByteArray(reinterpret_cast<const char*>(data), int(len)),
            QCryptographicHash::Sha256);
        std::memcpy(out, h.constData(), 32);
    };
    session_ = std::make_unique<RewindSession>(c, digest);

    wasConnected_ = false;
    failureSeen_  = false;
    noRetry_      = false;
    everConnected_ = false;
    refusalsInARow_ = 0;
    lastHealthMs_ = 0;
    rx_.reset();
    rtSeq_ = 0;
    txOpen_ = false;
    txVoicePackets_ = 0;
    txDropped_ = 0;
    rxBusy_ = false;
    rxSrc_.clear();
    loggedUnhandled_.clear();

    {   // recording of what the server sends (see DmrNetwork.h)
        const QString base = rxRecordBase();
        if (!base.isEmpty()) {
            static int links = 0;                 // a new file for each link of this run
            ++links;
            const QString path = base + (links > 1 ? QStringLiteral("_link%1").arg(links) : QString()) +
                                 QStringLiteral(".pcap");
            if (cap_.open(path.toStdString()))
                LOG_INFO("DmrNetwork", "recording received packets to " + path.toStdString());
            else
                LOG_WARN("DmrNetwork", "cannot write the recording " + path.toStdString());
        }
    }

    LOG_INFO("DmrNetwork", "login to " + host.toStdString() + ":" + std::to_string(port) +
             " as DMR ID " + std::to_string(dmrId_) +
             (talkgroup_ ? " talkgroup " + std::to_string(talkgroup_)
                         : std::string(" (listen only, no talkgroup)")));

    emit connectionInfo(host, port, socket_->localPort());

    clock_.start();
    session_->begin(now());
    flush();
    tick_.start();
}

// Replay: feed the server packets of a capture file to the receive path with
// their original spacing. No socket, no login, nothing is sent to the server.
void DmrNetwork::startReplay(const QString& path, quint16 port)
{
    replay_ = false;
    replayDone_ = false;
    replayUp_ = false;
    replayPk_.clear();
    replayNext_ = 0;
    replayFed_ = 0;
    replayDropped_ = 0;

    std::vector<RewindCapture::Datagram> all;
    std::string err;
    if (!RewindCapture::readPcap(path.toStdString(), all, err)) {
        LOG_ERROR("DmrNetwork", "replay: " + err);
        emit connectionHealthChanged(false, -1);
        return;
    }
    // Keep the Rewind datagrams the server sent. A capture made on the Pi also
    // holds our own keepalives, so pick by source port: the port given, or if
    // nothing came from it, the port most Rewind datagrams came from.
    std::map<uint16_t, unsigned> byPort;
    for (const RewindCapture::Datagram& d : all)
        if (d.data.size() >= Rewind::kHeaderSize &&
            std::memcmp(d.data.data(), Rewind::kSignature, 8) == 0)
            ++byPort[d.srcPort];
    uint16_t srvPort = port;
    if (byPort.find(srvPort) == byPort.end()) {
        unsigned best = 0;
        for (const auto& kv : byPort)
            if (kv.second > best) { best = kv.second; srvPort = kv.first; }
    }
    for (RewindCapture::Datagram& d : all)
        if (d.srcPort == srvPort && d.data.size() >= Rewind::kHeaderSize &&
            std::memcmp(d.data.data(), Rewind::kSignature, 8) == 0)
            replayPk_.push_back(std::move(d));
    if (replayPk_.empty()) {
        LOG_ERROR("DmrNetwork", "replay: no Rewind packets in " + path.toStdString());
        emit connectionHealthChanged(false, -1);
        return;
    }

    {
        bool ok = false;
        const int pct = qgetenv("PIDROID_RX_REPLAY_DROP").toInt(&ok);
        replayDropPct_ = (ok && pct > 0 && pct <= 60) ? pct : 0;
        replayRng_ = 1;                       // the same packets are dropped on every run

        // Only the first so many seconds of the file, if asked.
        const int secs = qgetenv("PIDROID_RX_REPLAY_SECONDS").toInt(&ok);
        if (ok && secs > 0) {
            const double end = replayPk_.front().t + double(secs);
            while (replayPk_.size() > 1 && replayPk_.back().t > end) replayPk_.pop_back();
        }
    }

    rx_.reset();
    rxBusy_ = false;
    rxSrc_.clear();
    loggedUnhandled_.clear();
    haveLast_ = false;
    replayT0_ = replayPk_.front().t;
    clock_.start();
    replayStartMs_ = 1000;                    // let the audio output settle first
    replayEndMs_ = 0;
    replay_ = true;

    char b[200];
    std::snprintf(b, sizeof(b), ": %u packets from port %u over %.1f s",
                  unsigned(replayPk_.size()), unsigned(srvPort),
                  replayPk_.back().t - replayPk_.front().t);
    LOG_INFO("DmrNetwork", "REPLAY of " + path.toStdString() + b +
             (replayDropPct_ ? ", dropping " + std::to_string(replayDropPct_) + "% of the audio packets"
                             : std::string()) + ". No login, nothing is sent to the server.");
    emit connectionInfo(QStringLiteral("replay"), port, 0);
    replayTimer_.start();
}

void DmrNetwork::onReplayTick()
{
    if (!replay_) return;
    // The link is reported as up here, on the first tick, and not inside
    // start(): the window arms its "no reply" timer after start() returns, so
    // a report made inside start() came too early and the light went to
    // "No reply from master" 8 s into every replay.
    if (!replayUp_) {
        replayUp_ = true;
        emit connectionHealthChanged(true, 0);
    }
    const quint64 t = now();
    if (t >= replayStartMs_) {
        const double elapsed = double(t - replayStartMs_) / 1000.0;
        while (replayNext_ < replayPk_.size() &&
               replayPk_[replayNext_].t - replayT0_ <= elapsed) {
            const RewindCapture::Datagram& d = replayPk_[replayNext_++];
            Rewind::Header h;
            const uint8_t* payload = nullptr;
            if (!Rewind::parse(d.data.data(), d.data.size(), h, payload)) continue;
            if (replayDropPct_ > 0 && h.type == Rewind::kAudioFrame) {
                replayRng_ = replayRng_ * 1664525u + 1013904223u;
                if (int((replayRng_ >> 16) % 100u) < replayDropPct_) { ++replayDropped_; continue; }
            }
            if (rx_.feed(h, payload, t)) ++replayFed_;
            replayEndMs_ = t;
        }
    }
    rx_.tick(t);
    dispatchRx();
    if (!replayDone_ && replayNext_ >= replayPk_.size() && t > replayEndMs_ + 3000) {
        replayDone_ = true;                   // any open call has timed out by now
        replayTimer_.stop();
        LOG_INFO("DmrNetwork", "REPLAY finished: " + std::to_string(replayFed_) +
                 " packets played" +
                 (replayDropPct_ ? ", " + std::to_string(replayDropped_) + " audio packets dropped on purpose"
                                 : std::string()));
        emit replayFinished();
    }
}

void DmrNetwork::stop()
{
    tick_.stop();
    replayTimer_.stop();
    endRxCall();
    if (replay_) {
        replay_ = false;
        replayPk_.clear();
        LOG_INFO("DmrNetwork", "replay stopped");
    }
    cap_.close();
    if (session_) {
        session_->close();     // queues CLOSE if a login is in progress or up
        flush();
        session_.reset();
        LOG_INFO("DmrNetwork", "stopped");
    }
    if (socket_->state() != QAbstractSocket::UnconnectedState) socket_->close();
    wasConnected_ = false;
}

// Called from the GUI thread (header, terminator) and from the encode thread
// (voice). A QUdpSocket belongs to the thread that owns this object, so a call
// from another thread is queued onto it; a call from the owner thread runs at
// once, which keeps the terminator ahead of stop() closing the socket. Voice
// queued by the encode thread but not yet run is sent first, so the terminator
// can never overtake the last voice packets.
void DmrNetwork::sendFrame(const QByteArray& frame)
{
    if (QThread::currentThread() == thread()) {
        QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);
        sendTx(frame);
        return;
    }
    QMetaObject::invokeMethod(this, [this, frame] { sendTx(frame); }, Qt::QueuedConnection);
}

bool DmrNetwork::canTransmit(QString& why) const
{
    if (replay_) {
        why = tr("Replay of a recording: transmit is off.");
        return false;
    }
    if (!session_ || !session_->connected()) {
        why = tr("Not logged in to the master yet.");
        return false;
    }
    if (rxBusy_) {
        why = tr("The channel is busy: %1 is transmitting.").arg(rxSrc_);
        return false;
    }
    return true;
}

void DmrNetwork::sendTx(const QByteArray& frame)
{
    uint16_t type = 0;
    const uint8_t* payload = nullptr;
    std::size_t n = 0;
    if (!DmrTx::splitFrame(reinterpret_cast<const uint8_t*>(frame.constData()),
                           std::size_t(frame.size()), type, payload, n)) {
        LOG_WARN("DmrNetwork", "sendFrame: frame too short, dropped");
        return;
    }
    if (!session_ || !session_->connected() || remotePort_ == 0 ||
        socket_->state() != QAbstractSocket::BoundState) {
        if (txDropped_++ == 0)
            LOG_WARN("DmrNetwork", "transmit frame dropped: not logged in");
        return;
    }

    const bool header = type == Rewind::kVoiceHeader;
    if (header) {
        txOpen_ = true;
        txVoicePackets_ = 0;
        txDropped_ = 0;
        LOG_INFO("DmrNetwork", "TX start: header sent 3 times");
    }
    const int copies = header ? 3 : 1;
    for (int i = 0; i < copies; ++i) {
        const std::vector<uint8_t> pkt =
            Rewind::build(type, Rewind::kFlagRealTime, rtSeq_++, payload, n);
        const qint64 w = socket_->writeDatagram(reinterpret_cast<const char*>(pkt.data()),
                                                qint64(pkt.size()), remoteAddr_, remotePort_);
        if (w != qint64(pkt.size()))
            LOG_WARN("DmrNetwork", "transmit send failed: " + socket_->errorString().toStdString());
    }
    if (type == Rewind::kAudioFrame)
        ++txVoicePackets_;
    if (type == Rewind::kVoiceTerminator) {
        LOG_INFO("DmrNetwork", "TX end: " + std::to_string(txVoicePackets_) + " voice packets (" +
                 std::to_string(txVoicePackets_ * 60) + " ms), " +
                 std::to_string(txDropped_) + " dropped");
        txOpen_ = false;
    }
}

void DmrNetwork::flush()
{
    if (!session_ || remotePort_ == 0 ||
        socket_->state() != QAbstractSocket::BoundState) return;
    for (const std::vector<uint8_t>& p : session_->takeOutgoing()) {
        const qint64 n = socket_->writeDatagram(reinterpret_cast<const char*>(p.data()),
                                                qint64(p.size()), remoteAddr_, remotePort_);
        if (n != qint64(p.size())) {
            LOG_WARN("DmrNetwork", "send failed: " + socket_->errorString().toStdString());
        } else {
            LOG_DEBUG("DmrNetwork", "TX " + std::to_string(n) + " bytes to " +
                      remoteAddr_.toString().toStdString() + ":" + std::to_string(remotePort_));
        }
    }
}

void DmrNetwork::onReadyRead()
{
    while (socket_->hasPendingDatagrams()) {
        QByteArray datagram;
        datagram.resize(int(socket_->pendingDatagramSize()));
        QHostAddress from;
        quint16 fromPort = 0;
        socket_->readDatagram(datagram.data(), datagram.size(), &from, &fromPort);

        // Only the server we logged in to may talk to us.
        if (!session_ || fromPort != remotePort_ || !sameHost(from, remoteAddr_)) {
            LOG_DEBUG("DmrNetwork", "dropped datagram from " + from.toString().toStdString() +
                      ":" + std::to_string(fromPort));
            continue;
        }

        const uint8_t* bytes = reinterpret_cast<const uint8_t*>(datagram.constData());
        if (cap_.isOpen())
            cap_.write(double(QDateTime::currentMSecsSinceEpoch()) / 1000.0,
                       remoteAddr_.toIPv4Address(), remotePort_,
                       socket_->localAddress().toIPv4Address(), socket_->localPort(),
                       bytes, std::size_t(datagram.size()));
        const RewindSession::Rx rx = session_->onPacket(bytes, std::size_t(datagram.size()), now());
        if (rx == RewindSession::Rx::Unhandled) {
            // Not a login packet: voice, if the decoder knows the type.
            Rewind::Header h;
            const uint8_t* payload = nullptr;
            if (!Rewind::parse(bytes, std::size_t(datagram.size()), h, payload)) {
                LOG_DEBUG("DmrNetwork", "unparsable datagram, " +
                          std::to_string(datagram.size()) + " bytes");
            } else if (!rx_.feed(h, payload, now())) {
                logUnhandled(h.type, payload, h.length);
            }
        }
    }
    dispatchRx();
    flush();
    checkState();
}

// A packet type the decoder does not use. The first of each type per login is
// logged at INFO with its first bytes, so a refusal of our transmit (for
// example FAILURE_CODE 0x0929) shows in the log; the rest go to DEBUG.
void DmrNetwork::logUnhandled(uint16_t type, const uint8_t* payload, std::size_t len)
{
    char head[48];
    std::snprintf(head, sizeof(head), "0x%04x", unsigned(type));
    std::string text = std::string("unhandled packet type ") + head +
                       ", " + std::to_string(len) + " byte(s)";
    if (len) {
        text += ":";
        for (std::size_t i = 0; i < len && i < 24; ++i) {
            std::snprintf(head, sizeof(head), " %02x", unsigned(payload[i]));
            text += head;
        }
    }
    if (loggedUnhandled_.insert(type).second) LOG_INFO("DmrNetwork", text);
    else                                      LOG_DEBUG("DmrNetwork", text);
}

void DmrNetwork::dispatchRx()
{
    using Ev = DmrRxDecoder::Event;
    for (const Ev& e : rx_.takeEvents()) {
        switch (e.kind) {
        case Ev::CallStart: {
            const QString src = QString::number(e.src);
            const QString dst = QString::number(e.dst);
            LOG_INFO("DmrNetwork", "call start from " + src.toStdString() + " to " +
                     dst.toStdString() + (e.flco == 3 ? " (private)" : "") +
                     (e.implicit ? " (no header seen)" : ""));
            callFrames_ = 0;
            callLost_   = 0;
            callFilled_ = 0;
            haveLast_   = false;
            rxBusy_ = true;
            rxSrc_  = src;
            emit streamStarted(src);
            emit callInfoUpdated(src, dst, e.flco == 3 ? uint8_t(0x03) : uint8_t(0x00));
            break;
        }
        case Ev::Frame:
            ++callFrames_;
            haveLast_ = true;
            emit ambeFrameReceived(QByteArray(reinterpret_cast<const char*>(e.frame), 9));
            break;
        case Ev::CallEnd:
            LOG_INFO("DmrNetwork", "call end from " + std::to_string(e.src) +
                     (e.timedOut ? " (no terminator, timed out)" : "") +
                     ": " + std::to_string(callFrames_) + " frames, " +
                     std::to_string(callLost_) + " packet(s) lost" +
                     (callFilled_ ? ", " + std::to_string(callFilled_) + " frame(s) filled" : std::string()));
            rxBusy_ = false;
            rxSrc_.clear();
            haveLast_ = false;          // nothing of this call may fill a later hole
            emit streamEnded(QString::number(e.src));
            break;
        case Ev::Alias:
            LOG_INFO("DmrNetwork", "talker alias: " + e.text);
            emit talkerAlias(QString::fromUtf8(e.text.c_str()));
            break;
        case Ev::Gap:
            callLost_ += unsigned(e.lost);
            LOG_DEBUG("DmrNetwork", "lost " + std::to_string(e.lost) + " packet(s) from the server");
            // Fill the hole so the audio keeps its timing. Only a hole in the
            // audio of the call in progress (not lost header copies or a lost
            // terminator between two calls), not before the first frame of a
            // call, and not for a long outage (that is a resync).
            if (haveLast_ && e.audioGap && e.lost <= kMaxFillPackets) {
                const unsigned frames = unsigned(e.lost) * 3;
                for (unsigned i = 0; i < frames; ++i) {
                    emit ambeFrameConcealed(QByteArray(), true);   // pitch continuation, decoder left alone
                    ++callFilled_;
                }
            }
            break;
        }
    }
}

// End a call that is still open (the link is going away, or logging in again,
// so the server's counters start over), then forget the decoder state. The
// decoder ends a call on time-out, so a time far in the future does it.
void DmrNetwork::endRxCall()
{
    rx_.tick(~uint64_t(0));
    dispatchRx();
    rx_.reset();
}

void DmrNetwork::onTick()
{
    if (!session_) return;
    const quint64 t = now();

    // Failed for a reason worth retrying: log in again after the pause.
    if (session_->state() == RewindSession::State::Failed && failureSeen_ &&
        !noRetry_ && t >= retryAt_) {
        LOG_INFO("DmrNetwork", "logging in again");
        failureSeen_ = false;
        endRxCall();
        rtSeq_ = 0;
        txOpen_ = false;
        session_->begin(t);
        flush();
        return;
    }

    session_->tick(t);
    rx_.tick(t);
    dispatchRx();
    flush();
    checkState();

    if (session_->connected() && t - lastHealthMs_ >= keepAliveMs_) {
        lastHealthMs_ = t;
        emit connectionHealthChanged(true, session_->staleSeconds(t));
    }
}

void DmrNetwork::checkState()
{
    if (!session_) return;
    const RewindSession::State st = session_->state();
    const quint64 t = now();

    if (st == RewindSession::State::Connected && !wasConnected_) {
        wasConnected_ = true;
        everConnected_ = true;
        refusalsInARow_ = 0;
        lastHealthMs_ = t;
        LOG_INFO("DmrNetwork", "login accepted");
        emit connectionHealthChanged(true, 0);
    } else if (st == RewindSession::State::LoggingIn && wasConnected_) {
        wasConnected_ = false;   // server asked us to log in again
    } else if (st == RewindSession::State::Failed && !failureSeen_) {
        failureSeen_  = true;
        wasConnected_ = false;
        const quint32 again = (session_->failReason() == RewindSession::Fail::BadPassword)
            ? refusalRetryDelayMs(everConnected_, ++refusalsInARow_, retryMs_) : 0;
        if (session_->failReason() == RewindSession::Fail::BadPassword && again > 0) {
            // Refused after a login that had been accepted: not a wrong
            // password. Treat it as a network problem and try again.
            retryAt_ = t + again;
            LOG_WARN("DmrNetwork", "login refused after an earlier accepted login (attempt " +
                     std::to_string(refusalsInARow_) + " of " + std::to_string(kLoginRefusalRetries) +
                     "); treating it as a network problem, will log in again in " +
                     std::to_string(again) + " ms");
            emit connectionHealthChanged(false, session_->staleSeconds(t));
        } else if (session_->failReason() == RewindSession::Fail::BadPassword) {
            noRetry_ = true;
            LOG_ERROR("DmrNetwork", "login refused (wrong password?). Not retrying.");
            emit connectionHealthChanged(false, session_->staleSeconds(t));
            emit loginFailed(QStringLiteral("BrandMeister refused the login. "
                                            "Check the DMR ID and password."));
        } else {
            retryAt_ = t + retryMs_;
            const char* why =
                session_->failReason() == RewindSession::Fail::NoResponse   ? "no answer from the server" :
                session_->failReason() == RewindSession::Fail::Silent       ? "server went silent" :
                session_->failReason() == RewindSession::Fail::ServerClosed ? "server closed the session" :
                                                                              "login failed";
            LOG_WARN("DmrNetwork", std::string(why) + "; will log in again in " +
                     std::to_string(retryMs_) + " ms");
            emit connectionHealthChanged(false, session_->staleSeconds(t));
        }
    }
}

} // namespace PiDroid
