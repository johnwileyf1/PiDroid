// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Tests DmrTalkgroups (the BrandMeister talkgroup list behind the
//           TG box) with no network: parsing (names with \u escapes, odd keys,
//           empty names, wrong JSON), lookup, the download guard that must
//           never replace a good list, the cache file written by a good
//           download, and the snapshot shipped in gui/bm_talkgroups.json.
// Usage   : test_dmr_talkgroups   (exit status 0 = pass)

#include "core/DmrTalkgroups.h"
#include "app/PiPaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <cstdio>

using namespace PiDroid;

static int g_checks = 0, g_failed = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_failed; \
    std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    // --- parse -------------------------------------------------------------
    const QByteArray body =
        "{\"3148\":\"Texas - 10 Minute Limit\",\"91\":\"World-wide\","
        "\"202\":\"\\u0394\\u03b9\\u03b5\\u03b8\\u03bd\\u03ad\\u03c2\","
        "\"abc\":\"not a number\",\"0\":\"zero\",\"99999999\":\"too big\","
        "\"7\":\"\",\"8\":\"  Regional   area \",\"9\":5}";
    QVector<DmrTalkgroup> v = DmrTalkgroups::parse(body);
    CHECK(v.size() == 4);                         // 91, 202, 8, 3148 survive
    CHECK(v.size() == 4 && v[0].id == 8 && v[1].id == 91 && v[2].id == 202 && v[3].id == 3148);
    CHECK(v.size() == 4 && v[0].name == "Regional area");   // trimmed, spaces collapsed
    CHECK(v.size() == 4 && v[2].name.size() == 7 && v[2].name[0].unicode() == 0x0394);  // \u escapes
    CHECK(DmrTalkgroups::parse("").isEmpty());
    CHECK(DmrTalkgroups::parse("<html>not json</html>").isEmpty());
    CHECK(DmrTalkgroups::parse("[1,2,3]").isEmpty());

    CHECK(DmrTalkgroups::displayText(3148, "Texas") == "3148  Texas");
    CHECK(DmrTalkgroups::displayText(5, QString()) == "5");

    // --- cache and the download guard (PIDROID_HOME points at a temp dir) --
    QTemporaryDir tmp;
    CHECK(tmp.isValid());
    qputenv("PIDROID_HOME", tmp.path().toLocal8Bit());
    CHECK(DmrTalkgroups::cachePath().startsWith(tmp.path()));

    DmrTalkgroups t;
    CHECK(t.cacheIsStale());                      // no cache file yet
    CHECK(t.groups().isEmpty());
    CHECK(t.nameFor(91).isEmpty());

    QString why;
    CHECK(!t.acceptDownload("<html>bot challenge</html>", &why));   // junk
    CHECK(!why.isEmpty());
    CHECK(!QFile::exists(DmrTalkgroups::cachePath()));
    CHECK(t.groups().isEmpty());

    QJsonObject big;                              // a believable download
    for (int i = 1; i <= 300; ++i)
        big[QString::number(i * 3)] = QString("Group %1").arg(i * 3);
    big["91"] = "World-wide";
    const QByteArray good = QJsonDocument(big).toJson(QJsonDocument::Compact);
    CHECK(t.acceptDownload(good, &why));
    CHECK(t.groups().size() == 301 || t.groups().size() == 300);
    CHECK(t.nameFor(91) == "World-wide");
    CHECK(t.nameFor(92).isEmpty());
    CHECK(t.source() == "download");
    CHECK(QFile::exists(DmrTalkgroups::cachePath()));
    CHECK(!t.cacheIsStale());

    const int before = t.groups().size();
    CHECK(!t.acceptDownload("{\"1\":\"Local\"}", &why));            // too short: keep the good list
    CHECK(t.groups().size() == before);
    CHECK(t.nameFor(91) == "World-wide");

    DmrTalkgroups t2;                             // a new run reads the cache
    CHECK(t2.loadCache() == before);
    CHECK(t2.source() == "cache");
    CHECK(t2.nameFor(91) == "World-wide");

    // --- the snapshot shipped in the tree ----------------------------------
#ifdef TG_SNAPSHOT
    DmrTalkgroups t3;
    const int n = t3.loadFile(QString::fromLatin1(TG_SNAPSHOT));
    std::printf("  snapshot %s: %d talkgroups\n", TG_SNAPSHOT, n);
    CHECK(n >= 10);
    CHECK(t3.nameFor(91).contains("World", Qt::CaseInsensitive));
    CHECK(!t3.nameFor(93).isEmpty());
    CHECK(!t3.nameFor(3148).isEmpty());
#endif

    std::printf("test_dmr_talkgroups: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
