// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

// include/core/DmrDirectory.h
//
// Looks up the callsign and name behind a DMR ID on RadioID.net, in the
// background, once per newly heard ID. Answers are kept in memory and in
// <config>/pidroid/DmrUsers.tsv so a known ID costs no network traffic.
// Only the DMR ID is sent. Turned off by the "Look up callsigns online"
// setting. GUI thread only.

#include <QObject>
#include <QHash>
#include <QString>

class QNetworkAccessManager;

namespace PiDroid {

struct DmrUser
{
    QString callsign;       // upper case; empty = the ID is not in the database
    QString name;           // first name and surname
    QString place;          // city, state, country
    qint64  fetched = 0;    // seconds since epoch
};

class DmrDirectory : public QObject
{
    Q_OBJECT

public:
    explicit DmrDirectory(QObject* parent = nullptr);

    // Ask for an ID. If a fresh answer is already held, userFound() is
    // emitted on the next event-loop pass; otherwise a request is started.
    // Nothing happens for ID 0 or when the setting is off.
    void lookup(quint32 id);

    // The held answer for an ID, if there is a usable one (callsign not empty).
    bool cached(quint32 id, DmrUser* out) const;

    // Pull the first record out of a RadioID.net answer. Returns false if the
    // text is not a valid answer; an ID that is not listed returns true with
    // an empty callsign.
    static bool parseReply(const QByteArray& json, quint32 id, DmrUser* out);

signals:
    void userFound(quint32 id, const QString& callsign,
                   const QString& name, const QString& place);

private slots:
    void onReplyFinished();

private:
    bool fresh(const DmrUser& u) const;
    void load();
    void save() const;
    static QString cachePath();

    QNetworkAccessManager*   nam_ = nullptr;
    QHash<quint32, DmrUser>  users_;
    QHash<quint32, bool>     pending_;
    QHash<quint32, qint64>   failedAt_;
};

} // namespace PiDroid
