// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

// include/ysf/YsfReflectorList.h
//
// YSF reflector directory for the Settings dropdown.
//
// Source : http://www.pistar.uk/downloads/YSF_Hosts.txt (mirror of the DVRef
//          registry; dvref.com itself sits behind a bot challenge).
// Format : '#' comment lines, then  ID;Name;Description;Host;Port;Count;
// Cache  : ~/.config/pidroid/YSFHosts.txt (verbatim copy of the download).
//
// Usage  : loadCache() gives an immediate list with no network wait.
//          If cacheIsStale() (missing or older than 24 h) call refresh();
//          updated() fires when a good download has replaced the list.

#include <QObject>
#include <QString>
#include <QVector>
#include <QByteArray>
#include <QNetworkAccessManager>

class QNetworkReply;

namespace PiDroid {

struct YsfReflector
{
    QString id;           // registry designator, e.g. "87708"
    QString name;         // e.g. "US-XLX979"
    QString description;  // e.g. "XLX979"
    QString host;         // IP address (already resolved in this list)
    quint16 port = 42000;

    // Text shown in the dropdown: "US-XLX979 (87708) - XLX979"
    QString displayText() const;
};

class YsfReflectorList : public QObject
{
    Q_OBJECT

public:
    explicit YsfReflectorList(QObject* parent = nullptr);

    // ~/.config/pidroid/YSFHosts.txt
    static QString cachePath();

    // Parse the cache file into the in-memory list.
    // Returns true if at least one entry was loaded.
    bool loadCache();

    // True if the cache file is missing or older than 24 hours.
    bool cacheIsStale() const;

    // Start an asynchronous download. No-op if one is already running.
    // On success the cache file is replaced, the list is re-parsed and
    // updated() is emitted. On any failure the existing cache and list are
    // left untouched and refreshFailed() is emitted.
    void refresh();

    const QVector<YsfReflector>& reflectors() const { return list_; }

    // Index of the entry matching host and port, or -1.
    int indexOfHostPort(const QString& host, quint16 port) const;

    // Parse raw file bytes. Skips '#' comments, blank lines and any line with
    // fewer than 5 fields or an invalid port. Public static so it can be
    // tested without the network.
    static QVector<YsfReflector> parse(const QByteArray& data);

signals:
    void updated();
    void refreshFailed(const QString& reason);

private slots:
    void onReplyFinished();

private:
    QNetworkAccessManager nam_;
    QNetworkReply*        reply_ = nullptr;
    QVector<YsfReflector> list_;
};

} // namespace PiDroid
