// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Tests DmrNetwork (Qt wrapper: socket, timer, SHA-256) against a
//           fake BrandMeister terminal server on localhost. No real network.
//           Scenarios: normal login with talkgroup and keepalives; wrong
//           password (3 attempts, then no retry); server goes silent (client
//           reports it and logs in again); datagrams from another source are
//           ignored; a bad host string is refused cleanly; received voice
//           (golden files replayed through the fake server) comes out as the
//           ModeNetwork signals in the right order with every frame intact;
//           a call cut off by stop() is ended; voice from a stranger is ignored.
//           The expected SHA-256 below is computed outside the program with
//           Python: sha256(c56ebe98 + "testpass").
// Usage   : test_dmr_network [golden_1.bin golden_2.bin]   (exit status 0 = pass)
//           The golden files can also be given in the environment variables
//           DMR_GOLDEN_1 and DMR_GOLDEN_2 (the CMake test does this). Without
//           them the replay scenario is skipped.

#include "dmr/DmrModeFramer.h"
#include "dmr/DmrNetwork.h"
#include "core/RewindCapture.h"
#include "dmr/RewindPacket.h"
#include "utils/Logger.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostAddress>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QThread>
#include <QUdpSocket>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>

using namespace PiDroid;

static int g_checks = 0, g_failed = 0;
static bool g_verbose = false;   // set PIDROID_TEST_VERBOSE=1 to trace packets
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_failed; \
    std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// Run the event loop until cond() is true or ms have passed.
static bool waitFor(const std::function<bool()>& cond, int ms)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
    return cond();
}

static void pauseMs(int ms)
{
    waitFor([] { return false; }, ms);
}

struct Rx { uint16_t type; uint32_t seq; QByteArray payload; uint16_t flags = 0; };

class FakeServer
{
public:
    enum Mode { Normal, Reject, MuteAfterLogin, Mute };

    explicit FakeServer(Mode m) : mode(m), muted(m == Mute)
    {
        const bool ok = sock.bind(QHostAddress(QHostAddress::LocalHost), quint16(0));
        if (!ok) std::printf("  fake server bind failed\n");
        if (g_verbose) std::printf("  [srv] bound %s:%u\n", sock.localAddress().toString().toLatin1().constData(),
                                   unsigned(sock.localPort()));
        QObject::connect(&sock, &QUdpSocket::readyRead, &sock, [this] { onReady(); });
    }

    quint16 port() const { return sock.localPort(); }

    // Send one datagram to the client (after it has logged in and spoken to us).
    void send(const std::vector<uint8_t>& datagram)
    {
        sock.writeDatagram(reinterpret_cast<const char*>(datagram.data()),
                           qint64(datagram.size()), peer, peerPort);
    }

    int count(uint16_t type) const
    {
        int n = 0;
        for (const Rx& r : rx) if (r.type == type) ++n;
        return n;
    }

    int countSeq0(uint16_t type) const
    {
        int n = 0;
        for (const Rx& r : rx) if (r.type == type && r.seq == 0) ++n;
        return n;
    }

    QUdpSocket sock;
    Mode mode;
    std::vector<Rx> rx;
    QByteArray raw;          // every byte received, for the "no password on the wire" check
    bool muted;
    bool authed = false;
    bool digestOk = false;

private:
    void reply(uint16_t type, const std::vector<uint8_t>& payload)
    {
        const std::vector<uint8_t> pkt = Rewind::build(type, 0, srvSeq++, payload.data(), payload.size());
        if (g_verbose) std::printf("  [srv] tx type=0x%04x len=%d to %s:%u\n", unsigned(type),
                                   int(payload.size()), peer.toString().toLatin1().constData(),
                                   unsigned(peerPort));
        sock.writeDatagram(reinterpret_cast<const char*>(pkt.data()), qint64(pkt.size()),
                           peer, peerPort);
    }

    void onReady()
    {
        while (sock.hasPendingDatagrams()) {
            QByteArray d;
            d.resize(int(sock.pendingDatagramSize()));
            sock.readDatagram(d.data(), d.size(), &peer, &peerPort);
            raw.append(d);
            if (g_verbose) std::printf("  [srv] rx %d bytes from %s:%u\n", int(d.size()),
                                       peer.toString().toLatin1().constData(), unsigned(peerPort));

            Rewind::Header h;
            const uint8_t* pl = nullptr;
            if (!Rewind::parse(reinterpret_cast<const uint8_t*>(d.constData()),
                               size_t(d.size()), h, pl))
                continue;
            Rx r;
            r.type = h.type;
            r.seq = h.sequence;
            r.flags = h.flags;
            r.payload = QByteArray(reinterpret_cast<const char*>(pl), h.length);
            rx.push_back(r);
            if (muted) continue;

            const std::vector<uint8_t> challenge = {0xc5, 0x6e, 0xbe, 0x98};
            switch (h.type) {
            case Rewind::kKeepAlive:
                if (!authed) reply(Rewind::kChallenge, challenge);
                else         reply(Rewind::kKeepAlive, {});
                break;
            case Rewind::kAuthentication: {
                const QByteArray expected = QByteArray::fromHex(
                    "4a1c52b2c29bb9f2af1a688353e0a6126b17a3349bd4eab8f6a7bdffb671ed47");
                if (mode != Reject && r.payload == expected) {
                    authed = true;
                    digestOk = true;
                    reply(Rewind::kKeepAlive, {});
                    reply(Rewind::kKeepAlive, {});
                    if (mode == MuteAfterLogin) muted = true;
                } else {
                    reply(Rewind::kChallenge, challenge);
                }
                break;
            }
            case Rewind::kSubscription:
                reply(Rewind::kSubscription, {});
                break;
            default:
                break;
            }
        }
    }

    QHostAddress peer;
    quint16 peerPort = 0;
    uint32_t srvSeq = 0;
};

// Golden file records: u32 time_ms, u16 length, datagram (built from real captures).
static bool readGolden(const char* path, std::vector<std::vector<uint8_t>>& out)
{
    std::FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    for (;;) {
        uint8_t h[6];
        if (std::fread(h, 1, 6, f) != 6) break;
        const unsigned len = h[4] | (h[5] << 8);
        std::vector<uint8_t> dg(len);
        if (std::fread(dg.data(), 1, len, f) != len) { std::fclose(f); return false; }
        out.push_back(dg);
    }
    std::fclose(f);
    return true;
}

// What the client emits for received voice, collected in order.
struct RxLog {
    std::vector<std::string> events;   // "S:src", "I:src>dst/mode", "E:src", "A:text"
    QByteArray frames;                 // all voice frames, back to back
    bool badFrameSize = false;
    int started = 0, ended = 0;
};

static void watchRx(DmrNetwork& net, RxLog& log)
{
    QObject::connect(&net, &ModeNetwork::streamStarted, [&log](const QString& src) {
        ++log.started;
        log.events.push_back("S:" + src.toStdString());
    });
    QObject::connect(&net, &ModeNetwork::callInfoUpdated,
                     [&log](const QString& src, const QString& dst, uint8_t mode) {
        log.events.push_back("I:" + src.toStdString() + ">" + dst.toStdString() + "/" +
                             std::to_string(int(mode)));
    });
    QObject::connect(&net, &ModeNetwork::ambeFrameReceived, [&log](const QByteArray& f) {
        if (f.size() != 9) log.badFrameSize = true;
        log.frames.append(f);
    });
    QObject::connect(&net, &ModeNetwork::streamEnded, [&log](const QString& src) {
        ++log.ended;
        log.events.push_back("E:" + src.toStdString());
    });
    QObject::connect(&net, &DmrNetwork::talkerAlias, [&log](const QString& t) {
        log.events.push_back("A:" + t.toStdString());
    });
}

static std::vector<uint8_t> lcPayload(uint8_t flco, uint32_t dst, uint32_t src)
{
    std::vector<uint8_t> p(12, 0);
    p[0] = flco;
    p[3] = uint8_t(dst >> 16); p[4] = uint8_t(dst >> 8); p[5] = uint8_t(dst);
    p[6] = uint8_t(src >> 16); p[7] = uint8_t(src >> 8); p[8] = uint8_t(src);
    return p;
}

static void setup(DmrNetwork& net)
{
    net.setDmrId(3111683);
    net.setPassword(QStringLiteral("testpass"));
    net.setTalkgroup(91);
    net.setDescription(QStringLiteral("TestApp 1.0"));
    net.setTimings(200, 300, 600, 300);   // keepalive, login timeout, silence, retry (ms)
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (std::getenv("PIDROID_TEST_VERBOSE")) {
        g_verbose = true;
        Logger::instance().setConsoleEcho(true);
        Logger::instance().setDebugEnabled(true);
    }

    // ---- 1. Normal login, subscription, keepalives, orderly close -----------
    std::printf("scenario 1: normal login\n");
    {
        FakeServer srv(FakeServer::Normal);
        DmrNetwork net;
        setup(net);
        bool healthy = false;
        int unhealthy = 0;
        quint16 infoPort = 0, infoLocal = 0;
        QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                         [&](bool ok, int) { if (ok) healthy = true; else ++unhealthy; });
        QObject::connect(&net, &ModeNetwork::connectionInfo,
                         [&](const QString&, quint16 p, quint16 l) { infoPort = p; infoLocal = l; });

        net.start(QStringLiteral("127.0.0.1"), srv.port(), QStringLiteral("K5GDE"));
        CHECK(waitFor([&] { return healthy; }, 3000));
        CHECK(infoPort == srv.port() && infoLocal != 0);

        CHECK(srv.rx.size() >= 3);
        if (srv.rx.size() >= 3) {
            // first packet: KEEP_ALIVE, sequence 0: DMR ID 3111683 LE, service 0x21, description
            CHECK(srv.rx[0].type == Rewind::kKeepAlive && srv.rx[0].seq == 0);
            CHECK(srv.rx[0].payload == QByteArray::fromHex("037b2f0021") + QByteArray("TestApp 1.0"));
            // second: AUTHENTICATION, sequence 1, digest matches the Python value
            CHECK(srv.rx[1].type == Rewind::kAuthentication && srv.rx[1].seq == 1);
        }
        CHECK(srv.digestOk);
        CHECK(srv.count(Rewind::kAuthentication) == 1);

        CHECK(waitFor([&] { return srv.count(Rewind::kSubscription) >= 1; }, 1000));
        for (const Rx& r : srv.rx)
            if (r.type == Rewind::kSubscription)
                CHECK(r.payload == QByteArray::fromHex("070000005b000000"));   // group voice, TG 91

        CHECK(waitFor([&] { return srv.count(Rewind::kKeepAlive) >= 4; }, 2500));
        CHECK(unhealthy == 0);
        CHECK(!srv.raw.contains("testpass"));

        net.stop();
        CHECK(waitFor([&] { return srv.count(Rewind::kClose) == 1; }, 1000));
    }

    // ---- 2. Wrong password: three attempts, then nothing ---------------------
    std::printf("scenario 2: wrong password\n");
    {
        FakeServer srv(FakeServer::Reject);
        DmrNetwork net;
        setup(net);
        bool healthy = false, failed = false;
        QString why;
        QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                         [&](bool ok, int) { if (ok) healthy = true; });
        QObject::connect(&net, &DmrNetwork::loginFailed,
                         [&](const QString& r) { failed = true; why = r; });

        net.start(QStringLiteral("127.0.0.1"), srv.port(), QString());
        CHECK(waitFor([&] { return failed; }, 3000));
        CHECK(srv.count(Rewind::kAuthentication) == 3);
        pauseMs(1200);                                          // well past login timeout and retry
        CHECK(srv.count(Rewind::kAuthentication) == 3);       // no fourth attempt
        CHECK(srv.count(Rewind::kKeepAlive) == 1);            // and no new login
        CHECK(!healthy);
        CHECK(!why.contains(QStringLiteral("testpass")));
        net.stop();
    }

    // ---- 3. Server goes silent: client reports it, then logs in again --------
    std::printf("scenario 3: silence and relogin\n");
    {
        FakeServer srv(FakeServer::MuteAfterLogin);
        DmrNetwork net;
        setup(net);
        bool healthy = false;
        int unhealthy = 0;
        QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                         [&](bool ok, int) { if (ok) healthy = true; else ++unhealthy; });

        net.start(QStringLiteral("127.0.0.1"), srv.port(), QString());
        CHECK(waitFor([&] { return healthy; }, 3000));
        CHECK(waitFor([&] { return unhealthy >= 1; }, 3000));
        CHECK(waitFor([&] { return srv.countSeq0(Rewind::kKeepAlive) >= 2; }, 3000));
        net.stop();
    }

    // ---- 4. Datagrams from another source are ignored -------------------------
    std::printf("scenario 4: foreign source\n");
    {
        FakeServer srv(FakeServer::Mute);
        QUdpSocket spoof;
        CHECK(spoof.bind(QHostAddress(QHostAddress::LocalHost), quint16(0)));
        DmrNetwork net;
        setup(net);
        bool healthy = false;
        quint16 local = 0;
        QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                         [&](bool ok, int) { if (ok) healthy = true; });
        QObject::connect(&net, &ModeNetwork::connectionInfo,
                         [&](const QString&, quint16, quint16 l) { local = l; });

        net.start(QStringLiteral("127.0.0.1"), srv.port(), QString());
        CHECK(waitFor([&] { return local != 0; }, 1000));
        const uint8_t ch[4] = {0xc5, 0x6e, 0xbe, 0x98};
        const std::vector<uint8_t> pkt = Rewind::build(Rewind::kChallenge, 0, 0, ch, 4);
        spoof.writeDatagram(reinterpret_cast<const char*>(pkt.data()), qint64(pkt.size()),
                            QHostAddress(QHostAddress::LocalHost), local);
        pauseMs(300);
        CHECK(srv.count(Rewind::kAuthentication) == 0);   // we never answered the stranger
        CHECK(!healthy);
        net.stop();
    }

    // ---- 5. Bad host string: refused cleanly, nothing sent -------------------
    std::printf("scenario 5: bad host\n");
    {
        FakeServer srv(FakeServer::Normal);
        DmrNetwork net;
        setup(net);
        int unhealthy = 0;
        bool info = false;
        QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                         [&](bool ok, int) { if (!ok) ++unhealthy; });
        QObject::connect(&net, &ModeNetwork::connectionInfo,
                         [&](const QString&, quint16, quint16) { info = true; });
        net.start(QStringLiteral("not.an.ip.address"), srv.port(), QString());
        pauseMs(100);
        CHECK(unhealthy == 1 && !info);
        CHECK(srv.rx.empty());
        net.stop();                                        // safe when never started
    }

    // ---- 6. Received voice: golden files replayed through the fake server ----
    std::printf("scenario 6: received voice (golden replay)\n");
    const char* golden1 = argc >= 3 ? argv[1] : std::getenv("DMR_GOLDEN_1");
    const char* golden2 = argc >= 3 ? argv[2] : std::getenv("DMR_GOLDEN_2");
    if (!golden1 || !golden2) {
        std::printf("  skipped (no golden files given)\n");
    } else {
        struct Golden { const char* path; int calls; int audioPackets; int aliases; };
        const Golden goldens[2] = { { golden1, 3, 781, 3 }, { golden2, 5, 248, 0 } };
        for (const Golden& g : goldens) {
            std::vector<std::vector<uint8_t>> dgs;
            CHECK(readGolden(g.path, dgs));
            FakeServer srv(FakeServer::Normal);
            RxLog log;                              // declared before net: outlives its signals
            DmrNetwork net;
            setup(net);
            net.setTimings(200, 300, 3000, 300);   // silence limit above the replay's length
            watchRx(net, log);
            bool healthy = false;
            int unhealthy = 0;
            QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                             [&](bool ok, int) { if (ok) healthy = true; else ++unhealthy; });
            net.start(QStringLiteral("127.0.0.1"), srv.port(), QString());
            CHECK(waitFor([&] { return healthy; }, 3000));

            QByteArray expectFrames;
            for (const std::vector<uint8_t>& dg : dgs) {
                Rewind::Header h;
                const uint8_t* pl = nullptr;
                if (!Rewind::parse(dg.data(), dg.size(), h, pl)) continue;
                if (h.type != Rewind::kVoiceHeader && h.type != Rewind::kAudioFrame &&
                    h.type != Rewind::kVoiceTerminator && h.type != Rewind::kEmbeddedData) continue;
                if (h.type == Rewind::kAudioFrame)
                    expectFrames.append(reinterpret_cast<const char*>(pl), 27);
                srv.send(dg);
                // Let the client read each datagram before the next goes out, so the
                // socket buffer never overflows.
                QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            }
            // The last call has no terminator: the client ends it after its time-out.
            CHECK(waitFor([&] { return log.ended >= g.calls; }, 5000));

            CHECK(log.started == g.calls && log.ended == g.calls);
            CHECK(!log.badFrameSize);
            CHECK(log.frames.size() == g.audioPackets * 27);
            CHECK(log.frames == expectFrames);                       // every frame, bit for bit
            CHECK(unhealthy == 0);
            int aliases = 0, infos = 0;
            for (const std::string& e : log.events) {
                if (e.rfind("A:", 0) == 0) ++aliases;
                if (e.rfind("I:", 0) == 0) { ++infos; CHECK(e.find(">91/0") != std::string::npos); }
            }
            CHECK(aliases == g.aliases);
            CHECK(infos == g.calls);
            // order within a call: start, then call info
            for (size_t i = 0; i < log.events.size(); ++i)
                if (log.events[i].rfind("S:", 0) == 0) {
                    CHECK(i + 1 < log.events.size() && log.events[i + 1].rfind("I:", 0) == 0);
                    if (i + 1 < log.events.size())
                        CHECK(log.events[i + 1].rfind("I:" + log.events[i].substr(2) + ">", 0) == 0);
                }
            if (!log.events.empty()) CHECK(log.events[0] == "S:9100001" || log.events[0].rfind("A:", 0) == 0);
            net.stop();
        }
    }

    // ---- 7. Call cut off by stop(); voice from a stranger is ignored ----------
    std::printf("scenario 7: stop mid-call, stranger's voice\n");
    {
        FakeServer srv(FakeServer::Normal);
        QUdpSocket spoof;
        CHECK(spoof.bind(QHostAddress(QHostAddress::LocalHost), quint16(0)));
        RxLog log;                                  // declared before net: outlives its signals
        DmrNetwork net;
        setup(net);
        watchRx(net, log);
        bool healthy = false;
        quint16 local = 0;
        QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                         [&](bool ok, int) { if (ok) healthy = true; });
        QObject::connect(&net, &ModeNetwork::connectionInfo,
                         [&](const QString&, quint16, quint16 l) { local = l; });
        net.start(QStringLiteral("127.0.0.1"), srv.port(), QString());
        CHECK(waitFor([&] { return healthy; }, 3000));

        // A stranger sends a call header: nothing happens.
        const std::vector<uint8_t> lc = lcPayload(0, 91, 4000001);
        const std::vector<uint8_t> bad = Rewind::build(Rewind::kVoiceHeader, Rewind::kFlagRealTime, 0,
                                                       lc.data(), lc.size());
        spoof.writeDatagram(reinterpret_cast<const char*>(bad.data()), qint64(bad.size()),
                            QHostAddress(QHostAddress::LocalHost), local);
        pauseMs(150);
        CHECK(log.started == 0);

        // The real server starts a private call and sends one audio packet, then we stop.
        const std::vector<uint8_t> lc2 = lcPayload(3, 3111683, 4000002);
        srv.send(Rewind::build(Rewind::kVoiceHeader, Rewind::kFlagRealTime, 0, lc2.data(), lc2.size()));
        std::vector<uint8_t> audio(27);
        for (size_t i = 0; i < audio.size(); ++i) audio[i] = uint8_t(i + 1);
        srv.send(Rewind::build(Rewind::kAudioFrame, Rewind::kFlagRealTime, 1, audio.data(), audio.size()));
        CHECK(waitFor([&] { return log.frames.size() == 27; }, 1000));
        CHECK(log.started == 1 && log.ended == 0);
        CHECK(log.events.size() >= 2 && log.events[1] == "I:4000002>3111683/3");   // private call = mode 3
        net.stop();
        CHECK(log.ended == 1);                                  // stop() ended the open call
        if (log.events.size() >= 1) CHECK(log.events.back() == "E:4000002");
    }

    // ---- 8. Transmit: header x3, voice, terminator, counters, busy channel ---
    std::printf("scenario 8: transmit\n");
    {
        FakeServer srv(FakeServer::Normal);
        DmrNetwork net;
        setup(net);
        QString why;

        // Before login: cannot transmit, and a frame sent anyway is dropped quietly.
        CHECK(!net.canTransmit(why) && !why.isEmpty());
        DmrModeFramer fr(3111683, 91);
        auto toBA = [](const std::vector<uint8_t>& v) {
            return QByteArray(reinterpret_cast<const char*>(v.data()), int(v.size()));
        };
        net.sendFrame(toBA(fr.buildHeader()));
        CHECK(srv.count(Rewind::kVoiceHeader) == 0);

        bool healthy = false;
        QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                         [&](bool ok, int) { if (ok) healthy = true; });
        net.start(QStringLiteral("127.0.0.1"), srv.port(), QString());
        CHECK(waitFor([&] { return healthy; }, 3000));
        CHECK(net.canTransmit(why));

        // Header goes out three times, voice once, terminator once; real-time counter 0..
        fr.startStream();
        net.sendFrame(toBA(fr.buildHeader()));
        uint8_t frames[27];
        for (int i = 0; i < 27; ++i) frames[i] = uint8_t(0x40 + i);
        net.sendFrame(toBA(fr.buildVoice(frames, 0)));
        CHECK(waitFor([&] { return srv.count(Rewind::kAudioFrame) == 1; }, 1000));
        CHECK(srv.count(Rewind::kVoiceHeader) == 3);
        uint32_t expectSeq = 0;
        for (const Rx& r : srv.rx) {
            if (r.type == Rewind::kVoiceHeader) {
                CHECK(r.flags == Rewind::kFlagRealTime && r.seq == expectSeq++);
                CHECK(r.payload.size() == 12 && r.payload.left(1) == QByteArray(1, '\0'));
                CHECK(uint8_t(r.payload[3]) == 0 && uint8_t(r.payload[4]) == 0 && uint8_t(r.payload[5]) == 91);
                CHECK(uint8_t(r.payload[6]) == 0x2F && uint8_t(r.payload[7]) == 0x7B && uint8_t(r.payload[8]) == 0x03);
            }
            if (r.type == Rewind::kAudioFrame) {
                CHECK(r.flags == Rewind::kFlagRealTime && r.seq == 3);
                CHECK(r.payload.size() == 27 && uint8_t(r.payload[0]) == 0x40 && uint8_t(r.payload[26]) == 0x5A);
            }
        }

        // A voice packet from another thread (the encode thread) is queued onto this one.
        const QByteArray v2 = toBA(fr.buildVoice(frames, 1));
        std::thread th([&] { net.sendFrame(v2); });
        th.join();
        // The terminator follows at once, before the queued voice packet has run:
        // it must still go out after it (voice seq 4, terminator seq 5).
        net.sendFrame(toBA(fr.buildTerminator()));
        CHECK(waitFor([&] { return srv.count(Rewind::kAudioFrame) == 2 &&
                                   srv.count(Rewind::kVoiceTerminator) == 1; }, 1000));
        for (const Rx& r : srv.rx)
            if (r.type == Rewind::kAudioFrame && r.payload.size() == 27) CHECK(r.seq == 3 || r.seq == 4);
        for (const Rx& r : srv.rx)
            if (r.type == Rewind::kVoiceTerminator)
                CHECK(r.flags == Rewind::kFlagRealTime && r.seq == 5 && r.payload.isEmpty());

        // A busy channel: while the server sends another station's call, we may not key.
        const std::vector<uint8_t> lcIn = lcPayload(0, 91, 2222222);
        for (uint32_t s = 0; s < 3; ++s)
            srv.send(Rewind::build(Rewind::kVoiceHeader, Rewind::kFlagRealTime, s, lcIn.data(), lcIn.size()));
        CHECK(waitFor([&] { return !net.canTransmit(why); }, 1000));
        CHECK(why.contains(QStringLiteral("2222222")));
        srv.send(Rewind::build(Rewind::kVoiceTerminator, Rewind::kFlagRealTime, 3, lcIn.data(), lcIn.size()));
        CHECK(waitFor([&] { return net.canTransmit(why); }, 1000));

        // An unknown packet type from the server is tolerated.
        srv.send(Rewind::build(0x0929, 0, 99, nullptr, 0));
        pauseMs(100);
        CHECK(net.canTransmit(why));
        net.stop();
    }

    // ---- 9. Lost packets are filled (loss concealment) ----------------------
    std::printf("scenario 9: loss concealment\n");
    // Pitch continuation with the decoder left alone: an empty frame with the
    // plc flag set; nothing is sent to the decoder for the lost frames.
    {
        FakeServer srv(FakeServer::Normal);
        RxLog log;
        std::vector<QByteArray> filled;             // what ambeFrameConcealed said, in order
        int plcCount = 0;                           // how many of them carried the plc flag
        DmrNetwork net;
        setup(net);
        watchRx(net, log);
        QObject::connect(&net, &ModeNetwork::ambeFrameConcealed,
                         [&filled, &plcCount](const QByteArray& r, bool plc) { filled.push_back(r); if (plc) ++plcCount; });
        bool healthy = false;
        QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                         [&](bool ok, int) { if (ok) healthy = true; });
        net.start(QStringLiteral("127.0.0.1"), srv.port(), QString());
        CHECK(waitFor([&] { return healthy; }, 3000));

        auto audioPacket = [](uint8_t base) {
            std::vector<uint8_t> a(27);
            for (size_t i = 0; i < a.size(); ++i) a[i] = uint8_t(base + i);
            return a;
        };
        const std::vector<uint8_t> lc = lcPayload(0, 91, 4000003);
        srv.send(Rewind::build(Rewind::kVoiceHeader, Rewind::kFlagRealTime, 0, lc.data(), lc.size()));

        // A packet lost before any audio arrived: nothing to repeat, nothing filled.
        const std::vector<uint8_t> a2 = audioPacket(10);
        srv.send(Rewind::build(Rewind::kAudioFrame, Rewind::kFlagRealTime, 2, a2.data(), a2.size()));
        CHECK(waitFor([&] { return log.frames.size() == 27; }, 1000));
        CHECK(filled.empty());

        // One packet lost (seq 3): 3 frames, all a repeat of the last good frame.
        const std::vector<uint8_t> a4 = audioPacket(50);
        srv.send(Rewind::build(Rewind::kAudioFrame, Rewind::kFlagRealTime, 4, a4.data(), a4.size()));
        CHECK(waitFor([&] { return log.frames.size() == 54; }, 1000));
        CHECK(filled.size() == 3);                   // pitch continuation, nothing for the decoder
        for (const QByteArray& f : filled) CHECK(f.isEmpty());
        CHECK(plcCount == 3);

        // Three packets lost (seq 5, 6, 7): 9 frames, all pitch continuation.
        filled.clear();
        plcCount = 0;
        const std::vector<uint8_t> a8 = audioPacket(90);
        srv.send(Rewind::build(Rewind::kAudioFrame, Rewind::kFlagRealTime, 8, a8.data(), a8.size()));
        CHECK(waitFor([&] { return log.frames.size() == 81; }, 1000));
        CHECK(filled.size() == 9 && plcCount == 9);     // nothing goes to the decoder
        for (const QByteArray& f : filled) CHECK(f.isEmpty());
        CHECK(!log.badFrameSize);                    // real frames are never altered

        // A huge jump is a resync, not a hole to fill.
        filled.clear();
        srv.send(Rewind::build(Rewind::kAudioFrame, Rewind::kFlagRealTime, 5000, a8.data(), a8.size()));
        CHECK(waitFor([&] { return log.frames.size() == 108; }, 1000));
        CHECK(filled.empty());
        net.stop();
    }

    // ---- 10. Only holes in a call's audio are filled -------------------------
    // Lost header copies and a lost terminator between two calls are not audio.
    std::printf("scenario 10: holes at call boundaries are not filled\n");
    {
        FakeServer srv(FakeServer::Normal);
        RxLog log;
        int filled = 0;
        DmrNetwork net;
        setup(net);
        watchRx(net, log);
        QObject::connect(&net, &ModeNetwork::ambeFrameConcealed,
                         [&filled](const QByteArray&, bool) { ++filled; });
        bool healthy = false;
        QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                         [&](bool ok, int) { if (ok) healthy = true; });
        net.start(QStringLiteral("127.0.0.1"), srv.port(), QString());
        CHECK(waitFor([&] { return healthy; }, 3000));

        auto audio = [&srv](uint32_t seq) {
            std::vector<uint8_t> a(27);
            for (size_t i = 0; i < a.size(); ++i) a[i] = uint8_t(seq * 3 + i);
            srv.send(Rewind::build(Rewind::kAudioFrame, Rewind::kFlagRealTime, seq, a.data(), a.size()));
        };
        const std::vector<uint8_t> lcA = lcPayload(0, 91, 4000010), lcB = lcPayload(0, 91, 4000011);

        // Call A: header, two audio packets. Its terminator (3) is lost; the next thing
        // heard is the header of call B (4).
        srv.send(Rewind::build(Rewind::kVoiceHeader, Rewind::kFlagRealTime, 0, lcA.data(), lcA.size()));
        audio(1); audio(2);
        CHECK(waitFor([&] { return log.frames.size() == 54; }, 1000));
        srv.send(Rewind::build(Rewind::kVoiceHeader, Rewind::kFlagRealTime, 4, lcB.data(), lcB.size()));
        CHECK(waitFor([&] { return log.started == 2; }, 1000));
        CHECK(log.ended == 1);
        CHECK(filled == 0);                          // the lost terminator is not audio

        // Call B: audio 5 and 6, then the last audio packet (7) is lost and the
        // terminator (8) arrives.
        audio(5); audio(6);
        CHECK(waitFor([&] { return log.frames.size() == 108; }, 1000));
        srv.send(Rewind::build(Rewind::kVoiceTerminator, Rewind::kFlagRealTime, 8, lcB.data(), lcB.size()));
        CHECK(waitFor([&] { return log.ended == 2; }, 1000));
        CHECK(filled == 0);                          // the call is over: nothing to fill

        // Call C: all three header copies (9, 10, 11) lost; audio 12 starts a call
        // with no header.
        audio(12);
        CHECK(waitFor([&] { return log.started == 3; }, 1000));
        CHECK(waitFor([&] { return log.frames.size() == 135; }, 1000));
        CHECK(filled == 0);                          // lost headers are not audio

        // Inside call C a lost audio packet (13) IS filled: 3 frames.
        audio(14);
        CHECK(waitFor([&] { return log.frames.size() == 162; }, 1000));
        CHECK(filled == 3);
        net.stop();
    }

    // ---- 11. Record what the server sends, then replay it --------------------
    std::printf("scenario 11: record and replay\n");
    {
        QTemporaryDir home;
        CHECK(home.isValid());
        qputenv("PIDROID_HOME", home.path().toLocal8Bit());
        qputenv("PIDROID_RX_RECORD", "1");

        // A live session against the fake server: one call with a lost packet.
        RxLog live;
        std::vector<int> liveFills;                  // 0 = silence-type (empty) fill with plc, as mode 4 sends
        quint16 srvPort = 0;
        {
            FakeServer srv(FakeServer::Normal);
            srvPort = srv.port();
            DmrNetwork net;
            setup(net);
            watchRx(net, live);
            QObject::connect(&net, &ModeNetwork::ambeFrameConcealed,
                             [&liveFills](const QByteArray& r, bool plc) { liveFills.push_back((r.isEmpty() ? 0 : 1) | (plc ? 2 : 0)); });
            bool healthy = false;
            QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                             [&](bool ok, int) { if (ok) healthy = true; });
            net.start(QStringLiteral("127.0.0.1"), srv.port(), QString());
            CHECK(waitFor([&] { return healthy; }, 3000));
            const std::vector<uint8_t> lc = lcPayload(0, 91, 4000020);
            for (uint32_t i = 0; i < 3; ++i)
                srv.send(Rewind::build(Rewind::kVoiceHeader, Rewind::kFlagRealTime, i, lc.data(), lc.size()));
            for (uint32_t seq : {3u, 4u, 5u, 7u, 8u, 9u, 10u, 11u, 12u, 13u}) {      // 6 is lost
                std::vector<uint8_t> a(27);
                for (size_t i = 0; i < a.size(); ++i) a[i] = uint8_t(seq * 5 + i);
                srv.send(Rewind::build(Rewind::kAudioFrame, Rewind::kFlagRealTime, seq, a.data(), a.size()));
                pauseMs(12);
            }
            srv.send(Rewind::build(Rewind::kVoiceTerminator, Rewind::kFlagRealTime, 14, lc.data(), lc.size()));
            CHECK(waitFor([&] { return live.ended == 1; }, 2000));
            CHECK(live.frames.size() == 10 * 27 && liveFills.size() == 3);
            net.stop();
        }
        qunsetenv("PIDROID_RX_RECORD");

        // The recording: one .pcap in <home>/logs/rxrec.
        QDir recDir(home.path() + QStringLiteral("/logs/rxrec"));
        const QStringList files = recDir.entryList(QStringList() << QStringLiteral("rx_*.pcap"), QDir::Files);
        CHECK(files.size() == 1);
        const QString pcap = files.isEmpty() ? QString() : recDir.filePath(files.first());
        std::vector<RewindCapture::Datagram> dg;
        std::string err;
        CHECK(!pcap.isEmpty() && RewindCapture::readPcap(pcap.toStdString(), dg, err));
        int voice = 0;
        for (const RewindCapture::Datagram& d : dg) {
            CHECK(d.srcPort == srvPort);             // only what the server sent
            Rewind::Header h; const uint8_t* pl = nullptr;
            if (Rewind::parse(d.data.data(), d.data.size(), h, pl) &&
                (h.type == Rewind::kVoiceHeader || h.type == Rewind::kAudioFrame || h.type == Rewind::kVoiceTerminator)) ++voice;
        }
        CHECK(voice == 3 + 10 + 1);

        // Replay: no server, no login. The same call comes out, frame for frame,
        // with the same lost packet filled the same way.
        // upInsideStart: "link is up" was already reported when start() returned.
        // It must not be: the window arms its "no reply" timer after
        // start() returns, so the report has to come later, from a timer tick.
        // finished (if given): wait for replayFinished() and count it.
        auto replay = [&](const QByteArray& dropPct, RxLog& log, std::vector<int>& fills, bool& sawHealthy, QString& txWhy,
                          bool* upInsideStart = nullptr, int* finished = nullptr) {
            qputenv("PIDROID_RX_REPLAY", pcap.toLocal8Bit());
            if (dropPct.isEmpty()) qunsetenv("PIDROID_RX_REPLAY_DROP"); else qputenv("PIDROID_RX_REPLAY_DROP", dropPct);
            DmrNetwork net;
            setup(net);
            watchRx(net, log);
            QObject::connect(&net, &ModeNetwork::ambeFrameConcealed,
                             [&fills](const QByteArray& r, bool plc) { fills.push_back((r.isEmpty() ? 0 : 1) | (plc ? 2 : 0)); });
            QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                             [&](bool ok, int) { if (ok) sawHealthy = true; });
            if (finished)
                QObject::connect(&net, &DmrNetwork::replayFinished, [finished] { ++*finished; });
            net.start(QStringLiteral("127.0.0.1"), srvPort, QString());
            if (upInsideStart) *upInsideStart = sawHealthy;
            net.canTransmit(txWhy);
            waitFor([&] { return log.ended >= 1; }, 6000);
            if (finished) waitFor([&] { return *finished >= 1; }, 6000);
            pauseMs(100);
            net.stop();
            qunsetenv("PIDROID_RX_REPLAY");
            qunsetenv("PIDROID_RX_REPLAY_DROP");
        };
        {
            RxLog again; std::vector<int> fills; bool ok = false, early = true; int finished = 0; QString why;
            replay(QByteArray(), again, fills, ok, why, &early, &finished);
            CHECK(ok);
            CHECK(!early);                                           // reported from a tick, not inside start()
            CHECK(finished == 1);                                    // the end of the recording is announced once
            CHECK(again.started == 1 && again.ended == 1);
            CHECK(again.frames == live.frames);
            CHECK(again.events == live.events);
            CHECK(fills == liveFills);
            CHECK(why.contains(QStringLiteral("Replay")));           // transmit is refused, and says why
        }
        {
            // The same replay with half of the audio packets thrown away on purpose:
            // fewer frames, and exactly the same ones on a second run.
            RxLog a, b; std::vector<int> fa, fb; bool oka = false, okb = false; QString w;
            replay("50", a, fa, oka, w);
            replay("50", b, fb, okb, w);
            CHECK(oka && okb);
            CHECK(a.frames.size() < live.frames.size() && a.frames.size() > 0);
            CHECK(a.frames == b.frames && fa == fb);
            CHECK(fa.size() > liveFills.size());                     // more holes, more fills
        }
        {
            // A file that is not there: the link reports failure, nothing else happens.
            qputenv("PIDROID_RX_REPLAY", (home.path() + QStringLiteral("/none.pcap")).toLocal8Bit());
            DmrNetwork net;
            setup(net);
            int bad = 0, good = 0;
            QObject::connect(&net, &ModeNetwork::connectionHealthChanged,
                             [&](bool ok, int) { if (ok) ++good; else ++bad; });
            net.start(QStringLiteral("127.0.0.1"), srvPort, QString());
            pauseMs(100);
            CHECK(bad == 1 && good == 0);
            net.stop();
            qunsetenv("PIDROID_RX_REPLAY");
        }
        qunsetenv("PIDROID_HOME");
    }

    std::printf("test_dmr_network: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
