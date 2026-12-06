// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/ysf/YsfReflectorList.cpp

#include "app/Version.h"
#include "app/PiPaths.h"
#include "ysf/YsfReflectorList.h"
#include "utils/LogMacros.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QUrl>
#include <QCollator>
#include <algorithm>

namespace PiDroid {

static const char* kListUrl      = "https://www.pistar.uk/downloads/YSF_Hosts.txt";
static const qint64 kMaxAgeSecs  = 24 * 60 * 60;   // refresh after 24 h
static const int    kMinEntries  = 100;            // sanity floor for a download

QString YsfReflector::displayText() const
{
    QString t = name + " (" + id + ")";
    if (!description.isEmpty() && description != name)
        t += " - " + description;
    return t;
}

YsfReflectorList::YsfReflectorList(QObject* parent)
    : QObject(parent)
{
}

QString YsfReflectorList::cachePath()
{
    return PiPaths::configRoot() + "/pidroid/YSFHosts.txt";
}

QVector<YsfReflector> YsfReflectorList::parse(const QByteArray& data)
{
    QVector<YsfReflector> out;
    const QList<QByteArray> lines = data.split('\n');
    out.reserve(lines.size());

    for (const QByteArray& raw : lines) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;

        const QStringList f = line.split(';');   // keeps empty fields
        if (f.size() < 5)
            continue;

        bool ok = false;
        const uint port = f[4].trimmed().toUInt(&ok);
        if (!ok || port < 1 || port > 65535)
            continue;

        YsfReflector r;
        r.id          = f[0].trimmed();
        r.name        = f[1].trimmed();
        r.description = f[2].trimmed();
        r.host        = f[3].trimmed();
        r.port        = static_cast<quint16>(port);

        if (r.id.isEmpty() || r.host.isEmpty())
            continue;
        if (r.name.isEmpty())
            r.name = r.id;

        out.append(r);
    }
    // The host file is unsorted; show the dropdowns in natural name order.
    QCollator coll;
    coll.setNumericMode(true);
    coll.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(out.begin(), out.end(),
                     [&coll](const YsfReflector& a, const YsfReflector& b) {
                         return coll.compare(a.name, b.name) < 0;
                     });
    return out;
}

bool YsfReflectorList::loadCache()
{
    QFile f(cachePath());
    if (!f.open(QIODevice::ReadOnly)) {
        LOG_INFO("YsfReflectorList", "no cache file yet");
        return false;
    }
    const QVector<YsfReflector> parsed = parse(f.readAll());
    if (parsed.isEmpty()) {
        LOG_WARN("YsfReflectorList", "cache file present but no entries parsed");
        return false;
    }
    list_ = parsed;
    LOG_INFO("YsfReflectorList",
                 "cache loaded: " + std::to_string(list_.size()) + " reflectors");
    return true;
}

bool YsfReflectorList::cacheIsStale() const
{
    const QFileInfo fi(cachePath());
    if (!fi.exists())
        return true;
    return fi.lastModified().secsTo(QDateTime::currentDateTime()) > kMaxAgeSecs;
}

int YsfReflectorList::indexOfHostPort(const QString& host, quint16 port) const
{
    const QString h = host.trimmed();
    for (int i = 0; i < list_.size(); ++i) {
        if (list_[i].port == port &&
            list_[i].host.compare(h, Qt::CaseInsensitive) == 0)
            return i;
    }
    return -1;
}

void YsfReflectorList::refresh()
{
    if (reply_)
        return;   // download already in progress

    QNetworkRequest req{QUrl(QString::fromLatin1(kListUrl))};
    req.setRawHeader("User-Agent", "PiDroid/" PIDROID_VERSION);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    req.setTransferTimeout(20000);
#endif

    LOG_INFO("YsfReflectorList", "refreshing reflector list");
    reply_ = nam_.get(req);
    connect(reply_, &QNetworkReply::finished,
            this, &YsfReflectorList::onReplyFinished);
}

void YsfReflectorList::onReplyFinished()
{
    QNetworkReply* reply = reply_;
    reply_ = nullptr;
    if (!reply)
        return;
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        const QString why = reply->errorString();
        LOG_WARN("YsfReflectorList", "download failed: " + why.toStdString());
        emit refreshFailed(why);
        return;
    }

    const QByteArray data = reply->readAll();
    LOG_INFO("YsfReflectorList", "HTTP " + std::to_string(
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()) +
        ", " + std::to_string(data.size()) + " bytes");
    const QVector<YsfReflector> parsed = parse(data);

    // Guard: a bot-challenge or error page parses to zero entries and must
    // never replace a good cache.
    if (parsed.size() < kMinEntries) {
        const QString why = QString("download did not look like a reflector list (%1 entries)")
                                .arg(parsed.size());
        LOG_WARN("YsfReflectorList", why.toStdString());
        emit refreshFailed(why);
        return;
    }

    const QString path = cachePath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    QSaveFile out(path);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(data);
        if (!out.commit())
            LOG_WARN("YsfReflectorList", "could not write cache file");
    } else {
        LOG_WARN("YsfReflectorList", "could not open cache file for writing");
    }

    list_ = parsed;
    LOG_INFO("YsfReflectorList",
                 "downloaded: " + std::to_string(list_.size()) + " reflectors");
    emit updated();
}

} // namespace PiDroid
