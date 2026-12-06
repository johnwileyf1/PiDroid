// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// tests/test_app_config.cpp
//
// Purpose : Proves the mode and DMR settings in AppConfig:
//           - defaults, a save/load round trip, range limits, mode parsing;
//           - the password is stored in the settings file and the file is
//             owner-only (mode 600), including a file that was loose, both
//             with PIDROID_HOME set (dev run) and unset (a normal install);
//           - clearing the password removes it from the file;
//           - a new install starts with no YSF reflector, no talkgroup and
//             "connect at start" off, and needs first-run setup until a
//             callsign is entered; an existing file keeps its reflector.
// Usage   : test_app_config home      (PIDROID_HOME set to a temp folder)
//           test_app_config nohome    (PIDROID_HOME unset, HOME = temp folder)
//           Exit status 0 = pass. Both runs use a temporary folder; the real
//           settings file is never touched (the nohome run refuses to go on if
//           HOME did not move).
// Deviations: none.

#include "app/AppConfig.h"
#include "app/PiPaths.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QTemporaryDir>

#include <cstdio>
#include <cstring>

using PiDroid::AppConfig;
using PiDroid::Mode;
using PiDroid::StartMode;
using PiDroid::StartMode;

static int g_checks = 0;
static int g_failed = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; \
    std::printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static QByteArray slurp(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    return f.readAll();
}

static void writeFile(const QString& path, const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(bytes);
        f.close();
    }
}

static bool ownerOnly(const QString& path)
{
    const QFile::Permissions all =
        QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
        QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup |
        QFile::ReadOther | QFile::WriteOther | QFile::ExeOther;
    const QFile::Permissions p = QFileInfo(path).permissions() & all;
    return p == (QFile::ReadOwner | QFile::WriteOwner);
}

static void testWithHome(const QString& tmp)
{
    qputenv("PIDROID_HOME", tmp.toLocal8Bit());
    CHECK(PiDroid::PiPaths::logDir() == tmp + "/logs");

    const QString ini = tmp + "/config/pidroid.ini";
    AppConfig& c = AppConfig::instance();

    // Defaults.
    CHECK(c.mode() == Mode::Ysf);
    CHECK(c.startMode() == StartMode::Ask);
    CHECK(c.startModeName() == "ask");
    CHECK(c.modeName() == "ysf");
    CHECK(c.dmrId() == 0);
    CHECK(c.dmrTalkgroup() == 0);
    CHECK(c.dmrPassword().isEmpty());
    CHECK(c.dmrHost() == "3102.master.brandmeister.network");
    CHECK(c.dmrPort() == 54006);
    CHECK(c.dmrRxGainDb() == 6);
    CHECK(c.dmrRxBufferMs() == 350);

    // A new install: nothing chosen for the user, first-run setup needed.
    CHECK(c.host().isEmpty());
    CHECK(c.defaultHost().isEmpty());
    CHECK(c.port() == 42000);
    CHECK(!c.dmrConnectAtStart());
    CHECK(!c.enableAtStart());
    CHECK(c.needsFirstRunSetup());
    c.setCallsign("  k5gde ");
    CHECK(c.callsign() == "K5GDE");
    CHECK(!c.needsFirstRunSetup());
    c.setCallsign("   ");
    CHECK(c.needsFirstRunSetup());

    // Round trip. Made-up values; the real ID and password never appear here.
    const QString pw = "test-pw-Aa1!";
    c.setMode(Mode::Dmr);
    c.setDmrId(1234567);
    c.setDmrPassword(pw);
    c.setDmrTalkgroup(91);
    c.setDmrHost("master.example.test");
    c.setDmrPort(54007);
    c.setDmrRxGainDb(10);
    c.setDmrRxBufferMs(420);
    c.setDmrConnectAtStart(true);

    CHECK(!QFile::exists(ini));
    c.save();
    CHECK(QFile::exists(ini));
    CHECK(ownerOnly(ini));

    const QByteArray text = slurp(ini);
    CHECK(text.contains("mode=dmr"));
    CHECK(text.contains("id=1234567"));
    CHECK(text.contains("talkgroup=91"));
    CHECK(text.contains("connectAtStart=true"));
    CHECK(text.contains(pw.toUtf8()));

    c.setMode(Mode::Ysf);
    c.setDmrId(1);
    c.setDmrPassword("x");
    c.setDmrTalkgroup(2);
    c.setDmrHost("other");
    c.setDmrPort(1);
    c.setDmrRxGainDb(0);
    c.setDmrRxBufferMs(200);
    c.setDmrConnectAtStart(false);
    c.load();
    CHECK(c.dmrConnectAtStart());
    CHECK(c.mode() == Mode::Dmr);
    CHECK(c.dmrId() == 1234567);
    CHECK(c.dmrPassword() == pw);
    CHECK(c.dmrTalkgroup() == 91);
    CHECK(c.dmrHost() == "master.example.test");
    CHECK(c.dmrPort() == 54007);
    CHECK(c.dmrRxGainDb() == 10);
    CHECK(c.dmrRxBufferMs() == 420);

    // A file that was loose goes back to owner-only on the next save.
    QFile::setPermissions(ini, QFile::ReadOwner | QFile::WriteOwner |
                               QFile::ReadGroup | QFile::ReadOther);
    CHECK(!ownerOnly(ini));
    c.setDmrPassword("other-pw-Bb2?");
    c.save();
    CHECK(ownerOnly(ini));
    const QByteArray text2 = slurp(ini);
    CHECK(text2.contains("other-pw-Bb2?"));
    CHECK(!text2.contains(pw.toUtf8()));

    // Clearing the password takes it out of the file.
    c.setDmrPassword("");
    c.save();
    const QByteArray text3 = slurp(ini);
    CHECK(!text3.contains("other-pw-Bb2?"));
    CHECK(!text3.contains("password"));
    c.load();
    CHECK(c.dmrPassword().isEmpty());

    // An existing install keeps its chosen reflector, and a file with no
    // host at all (a new install) leaves it blank.
    writeFile(ini, "[Connection]\ncallsign=K5GDE\nhost=example.test\nport=42001\n");
    c.load();
    CHECK(c.host() == "example.test");
    CHECK(c.port() == 42001);
    CHECK(!c.needsFirstRunSetup());
    writeFile(ini, "[Connection]\ncallsign=W1AW\n");
    c.setHost("");
    c.setPort(42000);
    c.load();
    CHECK(c.host().isEmpty());
    CHECK(c.port() == 42000);

    // 24-bit limits.
    c.setDmrId(0xFFFFFF);
    CHECK(c.dmrId() == 0xFFFFFF);
    c.setDmrId(0x1000000);
    CHECK(c.dmrId() == 0);
    c.setDmrTalkgroup(0xFFFFFF);
    CHECK(c.dmrTalkgroup() == 0xFFFFFF);
    c.setDmrTalkgroup(0x1000000);
    CHECK(c.dmrTalkgroup() == 0);

    // Receive gain is limited to -12..+24 dB, in the setter and from the file.
    c.setDmrRxGainDb(99);
    CHECK(c.dmrRxGainDb() == 24);
    c.setDmrRxGainDb(-99);
    CHECK(c.dmrRxGainDb() == -12);
    writeFile(ini, "[DMR]\nrxGainDb=40\n");
    c.load();
    CHECK(c.dmrRxGainDb() == 24);

    // Playback buffer is limited to 150..600 ms, in the setter and from the file.
    c.setDmrRxBufferMs(5000);
    CHECK(c.dmrRxBufferMs() == 600);
    c.setDmrRxBufferMs(10);
    CHECK(c.dmrRxBufferMs() == 150);
    writeFile(ini, "[DMR]\nrxBufferMs=9999\n");
    c.load();
    CHECK(c.dmrRxBufferMs() == 600);

    // Mode parsing and an out-of-range ID read from the file.
    writeFile(ini, "[General]\nmode=DMR\n[DMR]\nid=99999999\n");
    c.load();
    CHECK(c.mode() == Mode::Dmr);
    CHECK(c.dmrId() == 0);
    writeFile(ini, "[General]\nmode=banana\n");
    c.load();
    CHECK(c.mode() == Mode::Ysf);

    // Start-up behaviour: parsed, saved, and unknown text means ask.
    writeFile(ini, "[General]\nmode=dmr\nstartMode=YSF\n");
    c.load();
    CHECK(c.startMode() == StartMode::Ysf);
    CHECK(c.mode() == Mode::Dmr);            // last used is kept separately
    writeFile(ini, "[General]\nstartMode=dmr\n");
    c.load();
    CHECK(c.startMode() == StartMode::Dmr);
    writeFile(ini, "[General]\nstartMode=banana\n");
    c.load();
    CHECK(c.startMode() == StartMode::Ask);
    c.setStartMode(StartMode::Dmr);
    c.save();
    c.setStartMode(StartMode::Ask);
    c.load();
    CHECK(c.startMode() == StartMode::Dmr);  // survives save and load
    CHECK(c.startModeName() == "dmr");

    // Which mode a start-up setting begins in.
    CHECK(AppConfig::modeForStart(StartMode::Ysf, Mode::Dmr) == Mode::Ysf);
    CHECK(AppConfig::modeForStart(StartMode::Dmr, Mode::Ysf) == Mode::Dmr);
    CHECK(AppConfig::modeForStart(StartMode::Ask, Mode::Dmr) == Mode::Dmr);
    CHECK(AppConfig::modeForStart(StartMode::Ask, Mode::Ysf) == Mode::Ysf);
}

static void testNoHome(const QString& tmp)
{
    qunsetenv("PIDROID_HOME");
    qputenv("HOME", tmp.toLocal8Bit());

    // Safety: never go on if this could reach the real settings file.
    CHECK(QDir::homePath() == tmp);
    if (QDir::homePath() != tmp)
        return;

    CHECK(PiDroid::PiPaths::logDir().endsWith("/pidroid"));   // normal location
    CHECK(!PiDroid::PiPaths::logDir().endsWith("/logs"));

    const QString ini = tmp + "/.config/pidroid.ini";
    CHECK(PiDroid::PiPaths::iniFile() == ini);

    // A file that already holds a password (for example from a dev run).
    writeFile(ini, "[Connection]\ncallsign=K5GDE\n[DMR]\nid=42\npassword=old-file-pw\n");

    AppConfig& c = AppConfig::instance();
    c.load();
    CHECK(c.dmrId() == 42);
    CHECK(c.mode() == Mode::Ysf);              // no mode in the file
    CHECK(c.startMode() == StartMode::Ask);
    CHECK(c.dmrPassword() == "old-file-pw");   // a normal install keeps it too
    CHECK(c.callsign() == "K5GDE");

    // A new password is written, and the file ends up owner-only even though
    // it started out loose.
    QFile::setPermissions(ini, QFile::ReadOwner | QFile::WriteOwner |
                               QFile::ReadGroup | QFile::ReadOther);
    CHECK(!ownerOnly(ini));
    c.setDmrPassword("mem-pw-Cc3#");
    c.save();
    CHECK(c.dmrPassword() == "mem-pw-Cc3#");
    CHECK(ownerOnly(ini));

    const QByteArray text = slurp(ini);
    CHECK(text.contains("mem-pw-Cc3#"));
    CHECK(!text.contains("old-file-pw"));
    CHECK(text.contains("id=42"));
    CHECK(text.contains("mode=ysf"));
    CHECK(text.contains("callsign=K5GDE"));

    // A brand-new install: no file yet; saving a password creates it owner-only.
    QFile::remove(ini);
    c.setDmrPassword("fresh-pw-Dd4$");
    c.save();
    CHECK(QFile::exists(ini));
    CHECK(ownerOnly(ini));
    CHECK(slurp(ini).contains("fresh-pw-Dd4$"));

    // Clearing it removes it from the file.
    c.setDmrPassword("");
    c.save();
    CHECK(!slurp(ini).contains("fresh-pw-Dd4$"));
    CHECK(!slurp(ini).contains("password"));
}

int main(int argc, char** argv)
{
    const bool home   = argc > 1 && std::strcmp(argv[1], "home") == 0;
    const bool nohome = argc > 1 && std::strcmp(argv[1], "nohome") == 0;
    if (!home && !nohome) {
        std::printf("usage: test_app_config home|nohome\n");
        return 2;
    }

    QTemporaryDir dir;
    CHECK(dir.isValid());
    if (!dir.isValid())
        return 1;
    const QString tmp = QDir::cleanPath(dir.path());

    if (home)
        testWithHome(tmp);
    else
        testNoHome(tmp);

    std::printf("test_app_config %s: %d checks, %d failed\n",
                home ? "home" : "nohome", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
