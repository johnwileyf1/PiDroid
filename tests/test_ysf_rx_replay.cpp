// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Receive-path test for YSF with no radio and no network. A fake
//           reflector on localhost acknowledges the client's registration and
//           then sends the golden transmit frames (header, 14 voice packets,
//           terminator) to it. The test checks what the program would hand to
//           the rest of the pipeline: the stream start and end, the call info,
//           and all 70 AMBE frames, in order and bit for bit. It runs through
//           YsfModeNetwork, so it also covers the ModeNetwork signal relays.
// Usage   : test_ysf_rx_replay <golden file>      (exit status 0 = pass)
// Spec    : YSFNetwork.cpp protocol notes (155-byte YSFD frames, 14-byte
//           YSFP registration and ACK).
// Deviations: none. The golden frames come from tests/golden/ysf_tx_golden.bin,
//           built by YSFFrameBuilder; expected AMBE input is the same
//           makeAmbe() pattern the transmit test uses.

#include "ysf/YsfModeNetwork.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QHostAddress>
#include <QList>
#include <QStringList>
#include <QTimer>
#include <QUdpSocket>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

static const int    FRAME_LEN   = 155;
static const int    VOICE_COUNT = 14;
static const int    FRAME_COUNT = VOICE_COUNT + 2;   // header + voice + terminator

static int g_checks = 0;
static int g_failed = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; \
    std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

// Same pattern as test_ysf_tx_golden.cpp.
static void makeAmbe(int frameIdx, int slot, uint8_t* a7)
{
    for (int k = 0; k < 7; k++)
        a7[k] = static_cast<uint8_t>(frameIdx * 53 + slot * 29 + k * 17
                                     + 7 * frameIdx * slot + 0x5A);
    a7[6] &= 0x80;
}

static bool readFile(const char* path, std::vector<uint8_t>& out)
{
    FILE* fp = std::fopen(path, "rb");
    if (!fp) return false;
    uint8_t buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, fp)) > 0)
        out.insert(out.end(), buf, buf + n);
    std::fclose(fp);
    return true;
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    if (argc != 2) {
        std::printf("usage: %s <golden file>\n", argv[0]);
        return 2;
    }

    std::vector<uint8_t> golden;
    if (!readFile(argv[1], golden) ||
        golden.size() != size_t(FRAME_LEN) * FRAME_COUNT) {
        std::printf("cannot read golden file %s (or wrong size)\n", argv[1]);
        return 2;
    }

    // Fake reflector on an ephemeral localhost port.
    QUdpSocket reflector;
    if (!reflector.bind(QHostAddress(QHostAddress::LocalHost), quint16(0))) {
        std::printf("cannot bind the fake reflector socket\n");
        return 2;
    }

    PiDroid::YsfModeNetwork ymn;
    PiDroid::ModeNetwork&   net = ymn;     // the interface the program uses

    QList<QByteArray> ambe;
    QStringList       started, ended;
    int               infoCount = 0;
    QString           infoSrc, infoDst;
    bool              registered = false;
    QEventLoop        loop;

    QObject::connect(&net, &PiDroid::ModeNetwork::ambeFrameReceived,
                     [&](const QByteArray& a) { ambe.append(a); });
    QObject::connect(&net, &PiDroid::ModeNetwork::streamStarted,
                     [&](const QString& s) { started << s; });
    QObject::connect(&net, &PiDroid::ModeNetwork::streamEnded,
                     [&](const QString& s) { ended << s; loop.quit(); });
    QObject::connect(&net, &PiDroid::ModeNetwork::callInfoUpdated,
                     [&](const QString& src, const QString& dst, uint8_t) {
                         ++infoCount; infoSrc = src; infoDst = dst; });
    QObject::connect(&net, &PiDroid::ModeNetwork::connectionHealthChanged,
                     [&](bool reg, int) { if (reg) registered = true; });

    // When the client registers, ACK it and replay the golden frames.
    bool replied = false;
    QObject::connect(&reflector, &QUdpSocket::readyRead, [&]() {
        while (reflector.hasPendingDatagrams()) {
            QByteArray d;
            d.resize(int(reflector.pendingDatagramSize()));
            QHostAddress from;
            quint16      port = 0;
            reflector.readDatagram(d.data(), d.size(), &from, &port);

            if (replied || d.size() != 14 || !d.startsWith("YSFP"))
                continue;
            replied = true;

            const QByteArray ack = QByteArray("YSFP") + QByteArray(10, ' ');
            reflector.writeDatagram(ack, from, port);

            for (int i = 0; i < FRAME_COUNT; i++) {
                const QByteArray frame(
                    reinterpret_cast<const char*>(golden.data()) + i * FRAME_LEN,
                    FRAME_LEN);
                reflector.writeDatagram(frame, from, port);
            }
        }
    });

    QTimer::singleShot(3000, &loop, &QEventLoop::quit);   // give up after 3 s

    net.start(QStringLiteral("127.0.0.1"), reflector.localPort(),
              QStringLiteral("K5GDE"));
    loop.exec();
    net.stop();

    std::printf("rx: replay of the golden frames through YsfModeNetwork\n");

    CHECK(replied);
    CHECK(registered);

    CHECK(started.size() == 1);
    CHECK(started.size() == 1 && started[0] == "K5GDE");
    CHECK(ended.size() == 1);
    CHECK(ended.size() == 1 && ended[0] == "K5GDE");

    CHECK(infoCount == 1);
    CHECK(infoSrc == "K5GDE");
    CHECK(infoDst == "ALL");

    CHECK(ambe.size() == VOICE_COUNT * 5);
    if (ambe.size() == VOICE_COUNT * 5) {
        for (int n = 0; n < VOICE_COUNT; n++) {
            for (int s = 0; s < 5; s++) {
                uint8_t want[7];
                makeAmbe(n, s, want);
                const QByteArray& got = ambe[n * 5 + s];
                CHECK(got.size() == 7);
                CHECK(got.size() == 7 &&
                      std::memcmp(got.constData(), want, 7) == 0);
            }
        }
    }

    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
