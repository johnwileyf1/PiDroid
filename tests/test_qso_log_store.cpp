// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// tests/test_qso_log_store.cpp
//
// Purpose : Proves the QSO log store (include/core/QsoLogStore.h):
//           - plain-ASCII fields (the middle dot, accents);
//           - reading ADIF: records from earlier versions (with the middle dot, byte
//             lengths) are NOT damaged; unchanged records are written back
//             byte for byte; edited records keep unknown fields;
//           - damage: a cut-off record, a wrong length, text between records,
//             binary data, a missing end-of-header marker, a second marker;
//           - repair: the damaged file is set aside first (never overwritten),
//             the good records carry over, an empty log starts if none do;
//           - write, append and clear (clear keeps the old file as .bak);
//           - keys, the worked-before set, history, and when the prompt appears.
//           Everything happens in a temporary folder.
// Usage   : test_qso_log_store          Exit status 0 = pass.
// Deviations: none.

#include "core/QsoLogStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QTemporaryDir>

#include <cstdio>

using namespace PiDroid;

static int g_checks = 0;
static int g_failed = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; \
    std::printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static QByteArray slurp(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static void put(const QString& path, const QByteArray& b)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) { f.write(b); f.close(); }
}

// A record as an ADIF string, with correct byte lengths.
static QByteArray rec(const QList<QPair<QString, QString>>& fields)
{
    QByteArray r;
    for (const auto& f : fields) {
        const QByteArray v = f.second.toUtf8();
        r += "<" + f.first.toLatin1() + ":" + QByteArray::number(v.size()) + ">" + v + " ";
    }
    return r + "<EOR>\n";
}

static QByteArray goodRec(const QString& call, const QString& date, bool confirmed = true)
{
    QList<QPair<QString, QString>> f = {
        {"CALL", call}, {"QSO_DATE", date}, {"TIME_ON", "120000"},
        {"QSO_DATE_OFF", date}, {"TIME_OFF", "120030"}, {"MODE", "DIGITALVOICE"},
        {"SUBMODE", "DMR"}, {"APP_PIDROID_DMRID", "3147925"}, {"APP_PIDROID_TO", "91"}};
    if (confirmed) f.append(qMakePair(QString("APP_PIDROID_CONFIRMED"), QString("Y")));
    return rec(f);
}

static void testAscii()
{
    CHECK(qsoAscii("BrandMeister 3102  ·  TG 91 World-wide") == "BrandMeister 3102 - TG 91 World-wide");
    CHECK(qsoAscii("José Müller") == "Jose Muller");
    CHECK(qsoAscii("Straße Øyvind") == "Strasse Oyvind");
    CHECK(qsoAscii("a\tb\nc") == "a b c");
    CHECK(qsoAscii("  x   y  ") == "x y");
    CHECK(qsoAscii(QString::fromUtf8("\xE5\xB1\xB1")) == "?");        // a Chinese character: no ASCII form
    const QString s = qsoAscii(QString::fromUtf8("caf\xC3\xA9 \xC2\xB7 ok"));
    for (QChar c : s) CHECK(c.unicode() < 0x7F);
}

static void testReadEarlierLog()
{
    // The shape of an earlier record: middle dot in COMMENT and a lengths-in-bytes count.
    const QString comment = QString::fromUtf8("PiDroid: heard on BrandMeister 3102  \xC2\xB7  TG 91 World-wide (DMR ID 3147925). Verify two-way before submitting.");
    QByteArray file = qsoFreshHeader();
    file += rec({{"CALL", "KF4ZUN"}, {"NAME", "James"}, {"QSO_DATE", "20261206"}, {"TIME_ON", "163319"},
                 {"QSO_DATE_OFF", "20261206"}, {"TIME_OFF", "163339"}, {"MODE", "DIGITALVOICE"},
                 {"SUBMODE", "DMR"}, {"COMMENT", comment}, {"APP_PIDROID_DMRID", "3147925"}, {"APP_PIDROID_TO", "91"}});
    file += rec({{"CALL", "F4MTH"}, {"NAME", "Ligin"}, {"QSO_DATE", "20261206"}, {"TIME_ON", "163344"},
                 {"QSO_DATE_OFF", "20261206"}, {"TIME_OFF", "163419"}, {"MODE", "DIGITALVOICE"},
                 {"SUBMODE", "DMR"}, {"APP_PIDROID_DMRID", "2081751"}});
    CHECK(comment.toUtf8().size() == comment.size() + 1);       // the dot is two bytes
    const QsoParse p = parseQsoLog(file);
    CHECK(p.ok);
    CHECK(p.badRecords == 0);
    CHECK(p.records.size() == 2);
    CHECK(p.records[0].call() == "KF4ZUN");
    CHECK(!p.records[0].confirmed());                            // heard, from an earlier version
    CHECK(p.records[0].get("NAME") == "James");
    CHECK(p.records[0].startUtc().isValid());
    CHECK(p.records[0].startUtc().toString("HH:mm:ss") == "16:33:19");
    CHECK(p.records[0].endUtc().toString("HH:mm:ss") == "16:33:39");
    CHECK(p.header.endsWith("<EOH>\n"));

    // Unchanged records come back byte for byte.
    CHECK(p.records[0].toAdif() + "\n" + p.records[1].toAdif() + "\n" == file.mid(p.header.size()));

    // Editing one field keeps the rest, including a field PiDroid does not know.
    QsoRecord e = p.records[0];
    e.set("NAME", "James T");
    e.set("X_UNKNOWN", "keep");
    const QsoParse q = parseQsoLog(qsoFreshHeader() + e.toAdif() + "\n");
    CHECK(q.ok && q.records.size() == 1);
    CHECK(q.records[0].get("NAME") == "James T");
    CHECK(q.records[0].get("X_UNKNOWN") == "keep");
    CHECK(q.records[0].get("APP_PIDROID_TO") == "91");
    CHECK(q.records[0].get("COMMENT").contains("BrandMeister 3102"));          // untouched fields stay as read

    // A file with no header at all, starting with a field, is fine.
    CHECK(parseQsoLog(goodRec("W1AW", "20261206")).ok);
    CHECK(parseQsoLog(QByteArray()).ok);
    CHECK(parseQsoLog("  \n \n").ok);
    // Free text in the header is fine.
    CHECK(parseQsoLog("Any text I like\n<EOH>\n" + goodRec("W1AW", "20261206")).ok);
    // Extra, unknown fields and a type letter are fine.
    CHECK(parseQsoLog(qsoFreshHeader() + "<CALL:5:S>W1AW <FOO:3>bar <EOR>\n").ok);
    // Lower-case tags are fine.
    CHECK(parseQsoLog("<eoh>\n<call:5>W1AW <eor>\n").ok);
}

static void testDamage()
{
    const QByteArray good1 = goodRec("AAA1AA", "20261201");
    const QByteArray good2 = goodRec("BBB2BB", "20261202");
    const QByteArray good3 = goodRec("CCC3CC", "20261203");
    const QByteArray H = qsoFreshHeader();

    // Cut off in the middle of the last record.
    {
        QByteArray f = H + good1 + good2 + good3;
        f.chop(40);
        const QsoParse p = parseQsoLog(f);
        CHECK(!p.ok);
        CHECK(p.records.size() == 2);
        CHECK(p.badRecords == 1);
        CHECK(!p.problem.isEmpty());
    }
    // Cut off right after a field value (no <EOR>).
    {
        const QsoParse p = parseQsoLog(H + good1 + "<CALL:5>W1AW ");
        CHECK(!p.ok);
        CHECK(p.records.size() == 1);
        CHECK(p.badRecords == 1);
    }
    // A length that is too short: the field runs into the next one.
    {
        QByteArray bad = "<CALL:3>W1AW <QSO_DATE:8>20261204 <EOR>\n";
        const QsoParse p = parseQsoLog(H + good1 + bad + good3);
        CHECK(!p.ok);
        CHECK(p.records.size() == 2);                 // the two good ones around it
        CHECK(p.records[0].call() == "AAA1AA");
        CHECK(p.records[1].call() == "CCC3CC");
        CHECK(p.badRecords == 1);
    }
    // A length that is too long.
    {
        QByteArray bad = "<CALL:9>W1AW <QSO_DATE:8>20261204 <EOR>\n";
        const QsoParse p = parseQsoLog(H + good1 + bad + good3);
        CHECK(!p.ok);
        CHECK(p.records.size() == 2);
    }
    // Text between records.
    {
        const QsoParse p = parseQsoLog(H + good1 + "garbage here\n" + good2);
        CHECK(!p.ok);
        CHECK(p.records.size() == 2);
    }
    // Binary data.
    {
        QByteArray f = H + good1;
        f += QByteArray("\0\1\2\3", 4);
        f += good2;
        const QsoParse p = parseQsoLog(f);
        CHECK(!p.ok);
    }
    // Header text with no <EOH>.
    {
        const QsoParse p = parseQsoLog("PiDroid QSO log (ADIF)\n" + good1);
        CHECK(!p.ok);
    }
    // A second <EOH> inside the records.
    {
        const QsoParse p = parseQsoLog(H + good1 + "<EOH>\n" + good2);
        CHECK(!p.ok);
        CHECK(p.records.size() >= 1);
    }
    // A tag with no closing bracket.
    {
        const QsoParse p = parseQsoLog(H + good1 + "<CALL:5 W1AW\n");
        CHECK(!p.ok);
        CHECK(p.records.size() == 1);
    }
    // Pure noise.
    {
        const QsoParse p = parseQsoLog("this is not an ADIF file at all");
        CHECK(!p.ok);
        CHECK(p.records.isEmpty());
    }
}

static void testRepair(const QString& dir)
{
    const QString path = dir + "/repair/qso.adi";
    const QByteArray H = qsoFreshHeader();

    // Missing and empty files are fine.
    CHECK(!qsoCheckAndRepair(path).repaired);
    put(path, QByteArray());
    CHECK(!qsoCheckAndRepair(path).repaired);

    // A healthy file is left alone.
    const QByteArray healthy = H + goodRec("AAA1AA", "20261201") + goodRec("BBB2BB", "20261202");
    put(path, healthy);
    QsoRepairReport r = qsoCheckAndRepair(path);
    CHECK(!r.repaired && !r.failed);
    CHECK(slurp(path) == healthy);

    // A damaged file: set aside whole, the good records carried over.
    QByteArray damaged = H + goodRec("AAA1AA", "20261201") + "<CALL:9>X <EOR>\n" + goodRec("CCC3CC", "20261203");
    damaged += "<CALL:5>W1AW ";                        // and a cut-off tail
    put(path, damaged);
    r = qsoCheckAndRepair(path);
    CHECK(r.repaired && !r.failed);
    CHECK(r.recovered == 2);
    CHECK(r.skipped == 2);
    CHECK(!r.problem.isEmpty());
    CHECK(QFile::exists(r.setAsidePath));
    CHECK(r.setAsidePath.contains(".damaged_"));
    CHECK(slurp(r.setAsidePath) == damaged);           // the damaged file, untouched
    QsoParse p = parseQsoLog(slurp(path));
    CHECK(p.ok && p.records.size() == 2);
    CHECK(p.records[0].call() == "AAA1AA" && p.records[1].call() == "CCC3CC");
    CHECK(!qsoCheckAndRepair(path).repaired);          // and the new file is sound

    // A second damage the same second does not overwrite the first set-aside file.
    const QString first = r.setAsidePath;
    put(path, "total garbage");
    r = qsoCheckAndRepair(path);
    CHECK(r.repaired);
    CHECK(r.recovered == 0);
    CHECK(r.setAsidePath != first);
    CHECK(QFile::exists(first) && QFile::exists(r.setAsidePath));
    CHECK(slurp(r.setAsidePath) == "total garbage");
    p = parseQsoLog(slurp(path));
    CHECK(p.ok && p.records.isEmpty());                // a new, empty log
    CHECK(slurp(path).contains("<EOH>"));

    // qsoLoad repairs too, and reports it.
    put(path, H + goodRec("AAA1AA", "20261201") + "<CALL:5>W1AW ");
    QsoParse lp;
    QsoRepairReport lr;
    CHECK(qsoLoad(path, &lp, &lr));
    CHECK(lr.repaired && lr.recovered == 1);
    CHECK(lp.ok && lp.records.size() == 1);

    // qsoLoad of a missing file: an empty log, not an error.
    CHECK(qsoLoad(dir + "/nothing/qso.adi", &lp, &lr));
    CHECK(lp.records.isEmpty() && !lr.repaired);
}

static void testWriteAppendClear(const QString& dir)
{
    const QString path = dir + "/write/qso.adi";

    // Append to a missing file writes the header first.
    QsoNew n;
    n.myCall = "k5gde"; n.call = "kf4zun"; n.name = "James"; n.dest = "91";
    n.reflector = QString::fromUtf8("BrandMeister 3102  \xC2\xB7  TG 91 World-wide");
    n.dmrId = "3147925"; n.dmr = true;
    n.startUtc = QDateTime(QDate(2026, 12, 6), QTime(16, 33, 19), Qt::UTC);
    n.endUtc   = QDateTime(QDate(2026, 12, 6), QTime(16, 33, 39), Qt::UTC);
    const QsoRecord a = qsoMakeRecord(n);
    CHECK(a.call() == "KF4ZUN");
    CHECK(a.confirmed());
    CHECK(a.get("STATION_CALLSIGN") == "K5GDE");
    CHECK(a.get("SUBMODE") == "DMR");
    CHECK(a.get("QSO_DATE") == "20261206" && a.get("TIME_ON") == "163319");
    CHECK(a.get("TIME_OFF") == "163339");
    CHECK(a.get("APP_PIDROID_REFLECTOR") == "BrandMeister 3102 - TG 91 World-wide");
    CHECK(a.get("COMMENT").contains("logged by the operator"));
    CHECK(!a.get("COMMENT").contains("Verify two-way"));
    CHECK(qsoAppend(path, a));
    QByteArray f = slurp(path);
    CHECK(f.startsWith("PiDroid QSO log (ADIF)"));
    for (uchar c : f) CHECK(c < 0x80);                 // the whole new file is ASCII

    // A YSF record, notes of your own, a non-ASCII name.
    QsoNew y;
    y.myCall = "K5GDE"; y.call = "W5SFA"; y.name = QString::fromUtf8("Jos\xC3\xA9");
    y.reflector = "US-XLX979"; y.dest = "ALL"; y.notes = "Rag chew about the antenna";
    y.startUtc = QDateTime(QDate(2026, 12, 6), QTime(17, 0, 0), Qt::UTC);
    y.endUtc   = QDateTime(QDate(2026, 12, 6), QTime(17, 5, 0), Qt::UTC);
    const QsoRecord b = qsoMakeRecord(y);
    CHECK(b.get("SUBMODE") == "C4FM");
    CHECK(b.get("NAME") == "Jose");
    CHECK(b.get("COMMENT") == "Rag chew about the antenna");
    CHECK(!b.has("APP_PIDROID_DMRID"));
    QsoNew nr = y; nr.reflector.clear(); nr.notes.clear();
    const QsoRecord c = qsoMakeRecord(nr);
    CHECK(!c.has("APP_PIDROID_REFLECTOR"));
    CHECK(c.get("COMMENT") == "PiDroid: logged by the operator.");
    CHECK(qsoAppend(path, b));

    QsoParse p;
    CHECK(qsoLoad(path, &p));
    CHECK(p.ok && p.records.size() == 2);
    CHECK(p.records[0].call() == "KF4ZUN" && p.records[1].call() == "W5SFA");

    // Append repairs a damaged file first (and the set-aside copy exists).
    put(path, qsoFreshHeader() + goodRec("AAA1AA", "20261201") + "<CALL:5>W1AW ");
    QsoRepairReport rep;
    CHECK(qsoAppend(path, a, &rep));
    CHECK(rep.repaired && !rep.setAsidePath.isEmpty() && QFile::exists(rep.setAsidePath));
    CHECK(qsoLoad(path, &p));
    CHECK(p.ok && p.records.size() == 2);

    // Rewrite everything (edit and remove) through a temporary file.
    QList<QsoRecord> list = p.records;
    list[0].set("NAME", "Edited");
    list.removeAt(1);
    CHECK(qsoWriteAll(path, p.header, list));
    CHECK(qsoLoad(path, &p));
    CHECK(p.ok && p.records.size() == 1 && p.records[0].get("NAME") == "Edited");
    CHECK(!QFile::exists(path + ".new") && QDir(QFileInfo(path).absolutePath()).entryList(QStringList() << "*.tmp").isEmpty());

    // Clear: the old file becomes .bak, a new empty log starts.
    const QByteArray before = slurp(path);
    QString bak;
    CHECK(qsoClear(path, &bak));
    CHECK(bak == path + ".bak");
    CHECK(slurp(bak) == before);
    CHECK(qsoLoad(path, &p));
    CHECK(p.ok && p.records.isEmpty());
    CHECK(slurp(path) == qsoFreshHeader());

    // Clear again: the new .bak replaces the old one (one level only).
    QsoNew z = n; z.call = "N0CALL";
    CHECK(qsoAppend(path, qsoMakeRecord(z)));
    const QByteArray second = slurp(path);
    CHECK(qsoClear(path, &bak));
    CHECK(slurp(bak) == second);

    // Clear of an empty log has nothing to back up.
    CHECK(qsoClear(path, &bak));
    CHECK(bak.isEmpty());
    // Clear when the file is missing.
    QFile::remove(path);
    CHECK(qsoClear(path, &bak));
    CHECK(QFile::exists(path));
}

static void testAsking()
{
    QList<QsoRecord> recs;
    QsoNew n;
    n.myCall = "K5GDE"; n.call = "KF4ZUN"; n.dmrId = "3147925"; n.dmr = true; n.dest = "91";
    n.startUtc = QDateTime(QDate(2026, 12, 6), QTime(16, 33, 19), Qt::UTC);
    n.endUtc   = n.startUtc.addSecs(20);
    recs.append(qsoMakeRecord(n));

    QsoNew h = n; h.call = "F4MTH"; h.dmrId = "2081751"; h.confirmed = false;     // heard only
    recs.append(qsoMakeRecord(h));

    QsoNew old = n; old.startUtc = QDateTime(QDate(2026, 11, 20), QTime(10, 0, 0), Qt::UTC);
    old.endUtc = old.startUtc.addSecs(60);
    recs.append(qsoMakeRecord(old));

    const QSet<QString> keys = qsoConfirmedKeys(recs);
    CHECK(keys.contains(qsoKey("kf4zun", QDate(2026, 12, 6))));
    CHECK(keys.contains(qsoKey("3147925", QDate(2026, 12, 6))));
    CHECK(keys.contains(qsoKey("KF4ZUN", QDate(2026, 11, 20))));
    CHECK(!keys.contains(qsoKey("KF4ZUN", QDate(2026, 12, 7))));        // a new day asks again
    CHECK(!keys.contains(qsoKey("F4MTH", QDate(2026, 12, 6))));         // heard is not logged

    const QSet<QString> worked = qsoWorkedSet(recs);
    CHECK(worked.contains("KF4ZUN") && worked.contains("3147925"));
    CHECK(!worked.contains("F4MTH") && !worked.contains("2081751"));

    const QList<QsoRecord> hist = qsoHistory(recs, "kf4zun", "");
    CHECK(hist.size() == 2);
    CHECK(hist[0].startUtc() > hist[1].startUtc());                     // newest first
    CHECK(qsoHistory(recs, "", "3147925").size() == 2);                 // by DMR ID
    CHECK(qsoHistory(recs, "NOBODY", "").isEmpty());
    CHECK(qsoHistory(recs, "", "").isEmpty());

    // The prompt.
    QsoPromptInput in;
    in.callValid = true;
    in.msSinceTx = 60 * 1000;
    CHECK(qsoShouldPrompt(in));
    in.msSinceTx = kQsoPromptWindowMs;     CHECK(qsoShouldPrompt(in));          // exactly on the limit
    in.msSinceTx = kQsoPromptWindowMs + 1; CHECK(!qsoShouldPrompt(in));         // too long ago
    in.msSinceTx = -1;                     CHECK(!qsoShouldPrompt(in));         // you have not transmitted
    in.msSinceTx = 0;                      CHECK(qsoShouldPrompt(in));
    { QsoPromptInput x = in; x.callValid = false;    CHECK(!qsoShouldPrompt(x)); }
    { QsoPromptInput x = in; x.own = true;           CHECK(!qsoShouldPrompt(x)); }
    { QsoPromptInput x = in; x.parrot = true;        CHECK(!qsoShouldPrompt(x)); }
    { QsoPromptInput x = in; x.loggingOff = true;    CHECK(!qsoShouldPrompt(x)); }
    { QsoPromptInput x = in; x.loggedToday = true;   CHECK(!qsoShouldPrompt(x)); }
    { QsoPromptInput x = in; x.declinedToday = true; CHECK(!qsoShouldPrompt(x)); }
}

int main()
{
    QTemporaryDir dir;
    CHECK(dir.isValid());
    if (!dir.isValid()) return 1;
    const QString tmp = QDir::cleanPath(dir.path());

    testAscii();
    testReadEarlierLog();
    testDamage();
    testRepair(tmp);
    testWriteAppendClear(tmp);
    testAsking();

    std::printf("test_qso_log_store: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
