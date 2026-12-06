// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

// include/core/DmrTalkgroups.h
//
// The BrandMeister talkgroup directory behind the TG box in DMR mode.
//
// Source  : https://api.brandmeister.network/v2/talkgroup (public, no key).
//           One JSON object: {"91":"World-wide","93":"North America",...}
//           Names may carry \u escapes (non-Latin scripts); Qt decodes them.
// Cache   : <config>/pidroid/BMTalkgroups.json (verbatim copy of the download).
// Snapshot: a copy of the same file is compiled into the program
//           (gui/bm_talkgroups.json, resource :/data/bm_talkgroups.json) so the
//           box is full on a first run with no network. The cache wins as soon
//           as one exists.
//
// Usage   : loadCache() gives an immediate list with no network wait.
//           If cacheIsStale() (missing or older than 7 days) call refresh();
//           updated() fires when a good download has replaced the list.
//           A failed or odd-looking download never replaces a good list.
//           GUI thread only.

#include <QObject>
#include <QString>
#include <QVector>
#include <QByteArray>
#include <QNetworkAccessManager>

class QNetworkReply;

namespace PiDroid {

struct DmrTalkgroup
{
    quint32 id = 0;
    QString name;
};

class DmrTalkgroups : public QObject
{
    Q_OBJECT

public:
    explicit DmrTalkgroups(QObject* parent = nullptr);

    // <config>/pidroid/BMTalkgroups.json
    static QString cachePath();

    // Cache file if there is a good one, otherwise the built-in snapshot.
    // Returns the number of talkgroups loaded (0 = nothing usable).
    int loadCache();

    // Load one JSON file (used by loadCache and by the tests). Returns the
    // number of talkgroups, 0 if the file is missing or not a talkgroup list.
    int loadFile(const QString& path);

    // True if the cache file is missing or older than 7 days.
    bool cacheIsStale() const;

    // Start an asynchronous download. No-op if one is already running.
    void refresh();

    // Check a downloaded body and, if it looks like a talkgroup list, store it
    // in the cache and make it the current list. Returns false (list and cache
    // untouched) otherwise, with the reason in *why. Public for the tests.
    bool acceptDownload(const QByteArray& body, QString* why = nullptr);

    const QVector<DmrTalkgroup>& groups() const { return list_; }

    // Name of a talkgroup, or an empty string if it is not listed.
    QString nameFor(quint32 id) const;

    // Where the current list came from: "cache", "built-in snapshot" or "download".
    QString source() const { return source_; }

    // "3148  Texas - 10 Minute Limit"; just the number if there is no name.
    static QString displayText(quint32 id, const QString& name);

    // Parse the JSON body. Entries whose key is not a number from 1 to
    // 16777215, or whose name is empty, are skipped. Sorted by number.
    static QVector<DmrTalkgroup> parse(const QByteArray& json);

signals:
    void updated();
    void refreshFailed(const QString& reason);

private slots:
    void onReplyFinished();

private:
    QNetworkAccessManager nam_;
    QNetworkReply*        reply_ = nullptr;
    QVector<DmrTalkgroup> list_;
    QString               source_;
};

} // namespace PiDroid
