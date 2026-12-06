// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/core/DmrTalkgroups.cpp

#include "app/Version.h"
#include "app/PiPaths.h"
#include "core/DmrTalkgroups.h"
#include "utils/LogMacros.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QUrl>
#include <algorithm>

namespace PiDroid {

static const char*  kListUrl     = "https://api.brandmeister.network/v2/talkgroup";
static const char*  kSnapshotRes = ":/data/bm_talkgroups.json";
static const qint64 kMaxAgeSecs  = 7 * 24 * 60 * 60;   // refresh after 7 days
static const int    kMinEntries  = 200;                // sanity floor for a download

DmrTalkgroups::DmrTalkgroups(QObject* parent)
    : QObject(parent)
{
}

QString DmrTalkgroups::cachePath()
{
    return PiPaths::configRoot() + "/pidroid/BMTalkgroups.json";
}

QString DmrTalkgroups::displayText(quint32 id, const QString& name)
{
    return name.isEmpty() ? QString::number(id)
                          : QStringLiteral("%1  %2").arg(id).arg(name);
}

QVector<DmrTalkgroup> DmrTalkgroups::parse(const QByteArray& json)
{
    QVector<DmrTalkgroup> out;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return out;

    const QJsonObject obj = doc.object();
    out.reserve(obj.size());
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        bool ok = false;
        const uint id = it.key().trimmed().toUInt(&ok);
        if (!ok || id < 1 || id > 0xFFFFFFu)
            continue;
        if (!it.value().isString())
            continue;
        const QString name = it.value().toString().simplified();
        if (name.isEmpty())
            continue;
        DmrTalkgroup t;
        t.id   = id;
        t.name = name;
        out.append(t);
    }
    std::sort(out.begin(), out.end(),
              [](const DmrTalkgroup& a, const DmrTalkgroup& b) { return a.id < b.id; });
    return out;
}

int DmrTalkgroups::loadFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return 0;
    const QVector<DmrTalkgroup> parsed = parse(f.readAll());
    if (parsed.isEmpty())
        return 0;
    list_ = parsed;
    return list_.size();
}

int DmrTalkgroups::loadCache()
{
    int n = loadFile(cachePath());
    if (n > 0) {
        source_ = QStringLiteral("cache");
    } else {
        n = loadFile(QString::fromLatin1(kSnapshotRes));
        if (n > 0)
            source_ = QStringLiteral("built-in snapshot");
    }
    if (n > 0)
        LOG_INFO("DmrTalkgroups", "loaded " + std::to_string(n) + " talkgroups from "
                                  + source_.toStdString());
    else
        LOG_WARN("DmrTalkgroups", "no talkgroup list available (no cache, no snapshot)");
    return n;
}

bool DmrTalkgroups::cacheIsStale() const
{
    const QFileInfo fi(cachePath());
    if (!fi.exists())
        return true;
    return fi.lastModified().secsTo(QDateTime::currentDateTime()) > kMaxAgeSecs;
}

QString DmrTalkgroups::nameFor(quint32 id) const
{
    auto it = std::lower_bound(list_.begin(), list_.end(), id,
                               [](const DmrTalkgroup& t, quint32 v) { return t.id < v; });
    return (it != list_.end() && it->id == id) ? it->name : QString();
}

bool DmrTalkgroups::acceptDownload(const QByteArray& body, QString* why)
{
    const QVector<DmrTalkgroup> parsed = parse(body);

    // Guard: an error page or an empty answer parses to nothing and must
    // never replace a good list.
    if (parsed.size() < kMinEntries) {
        const QString msg = QString("download did not look like a talkgroup list (%1 entries)")
                                .arg(parsed.size());
        LOG_WARN("DmrTalkgroups", msg.toStdString());
        if (why) *why = msg;
        return false;
    }

    const QString path = cachePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(body);
        if (!out.commit())
            LOG_WARN("DmrTalkgroups", "could not write cache file");
    } else {
        LOG_WARN("DmrTalkgroups", "could not open cache file for writing");
    }

    list_   = parsed;
    source_ = QStringLiteral("download");
    LOG_INFO("DmrTalkgroups", "downloaded: " + std::to_string(list_.size()) + " talkgroups");
    return true;
}

void DmrTalkgroups::refresh()
{
    if (reply_)
        return;   // download already in progress

    QNetworkRequest req{QUrl(QString::fromLatin1(kListUrl))};
    req.setRawHeader("User-Agent", "PiDroid/" PIDROID_VERSION);
    req.setRawHeader("Accept", "application/json");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    req.setTransferTimeout(20000);
#endif

    LOG_INFO("DmrTalkgroups", "refreshing talkgroup list");
    reply_ = nam_.get(req);
    connect(reply_, &QNetworkReply::finished,
            this, &DmrTalkgroups::onReplyFinished);
}

void DmrTalkgroups::onReplyFinished()
{
    QNetworkReply* reply = reply_;
    reply_ = nullptr;
    if (!reply)
        return;
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        const QString why = reply->errorString();
        LOG_WARN("DmrTalkgroups", "download failed: " + why.toStdString());
        emit refreshFailed(why);
        return;
    }

    const QByteArray data = reply->readAll();
    LOG_INFO("DmrTalkgroups", "HTTP " + std::to_string(
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()) +
        ", " + std::to_string(data.size()) + " bytes");

    QString why;
    if (!acceptDownload(data, &why)) {
        emit refreshFailed(why);
        return;
    }
    emit updated();
}

} // namespace PiDroid
