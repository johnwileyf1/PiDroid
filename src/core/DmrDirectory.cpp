// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "core/DmrDirectory.h"
#include "app/AppConfig.h"
#include "app/PiPaths.h"
#include "app/Version.h"
#include "utils/LogMacros.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QTimer>
#include <QStringList>
#include <QUrl>

#include <algorithm>
#include <string>

namespace PiDroid {

namespace {
const qint64 kFoundTtlSecs    = 14 * 24 * 3600;   // a listed ID: ask again after 14 days
const qint64 kNotListedSecs   = 1 * 24 * 3600;    // an unlisted ID: ask again after a day
const qint64 kRetryAfterFail  = 300;              // no retry for 5 minutes after an error
const int    kMaxKept         = 2000;

qint64 nowSecs() { return QDateTime::currentSecsSinceEpoch(); }

QString clean(QString s)
{
    s.replace(QLatin1Char('\t'), QLatin1Char(' '));
    s.replace(QLatin1Char('\n'), QLatin1Char(' '));
    s.replace(QLatin1Char('\r'), QLatin1Char(' '));
    return s.simplified();
}
} // namespace

DmrDirectory::DmrDirectory(QObject* parent)
    : QObject(parent)
{
    nam_ = new QNetworkAccessManager(this);
    load();
}

QString DmrDirectory::cachePath()
{
    return PiPaths::configRoot() + QStringLiteral("/pidroid/DmrUsers.tsv");
}

bool DmrDirectory::fresh(const DmrUser& u) const
{
    const qint64 age = nowSecs() - u.fetched;
    return age >= 0 && age < (u.callsign.isEmpty() ? kNotListedSecs : kFoundTtlSecs);
}

bool DmrDirectory::cached(quint32 id, DmrUser* out) const
{
    const auto it = users_.constFind(id);
    if (it == users_.constEnd() || it->callsign.isEmpty())
        return false;
    if (out) *out = *it;
    return true;
}

void DmrDirectory::lookup(quint32 id)
{
    if (id == 0 || !AppConfig::instance().dmrLookup())
        return;

    const auto it = users_.constFind(id);
    if (it != users_.constEnd() && fresh(*it)) {
        if (!it->callsign.isEmpty()) {
            const DmrUser u = *it;
            QTimer::singleShot(0, this, [this, id, u]() {
                emit userFound(id, u.callsign, u.name, u.place);
            });
        }
        return;
    }
    if (pending_.contains(id))
        return;
    const auto f = failedAt_.constFind(id);
    if (f != failedAt_.constEnd() && nowSecs() - *f < kRetryAfterFail)
        return;

    QUrl url(QStringLiteral("https://database.radioid.net/api/dmr/user/"));
    url.setQuery(QStringLiteral("id=%1").arg(id));
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent",
                     QByteArray("PiDroid/") + QByteArray(PIDROID_VERSION));
    req.setRawHeader("Accept", "application/json");
#if QT_VERSION >= QT_VERSION_CHECK(5, 9, 0)
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
#endif
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    req.setTransferTimeout(8000);
#endif

    pending_.insert(id, true);
    QNetworkReply* reply = nam_->get(req);
    reply->setProperty("dmrId", id);
    connect(reply, &QNetworkReply::finished, this, &DmrDirectory::onReplyFinished);
}

void DmrDirectory::onReplyFinished()
{
    QNetworkReply* reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply)
        return;
    reply->deleteLater();

    const quint32 id = reply->property("dmrId").toUInt();
    pending_.remove(id);

    if (reply->error() != QNetworkReply::NoError) {
        failedAt_.insert(id, nowSecs());
        LOG_WARN("DmrDirectory", "lookup of " + std::to_string(id) + " failed: "
                                     + reply->errorString().toStdString());
        return;
    }

    DmrUser u;
    if (!parseReply(reply->readAll(), id, &u)) {
        failedAt_.insert(id, nowSecs());
        LOG_WARN("DmrDirectory", "lookup of " + std::to_string(id)
                                     + ": unreadable answer");
        return;
    }
    u.fetched = nowSecs();
    users_.insert(id, u);
    failedAt_.remove(id);
    save();

    LOG_INFO("DmrDirectory", "DMR ID " + std::to_string(id) + " = " +
                                 (u.callsign.isEmpty() ? std::string("(not listed)")
                                                       : u.callsign.toStdString()));
    if (!u.callsign.isEmpty())
        emit userFound(id, u.callsign, u.name, u.place);
}

bool DmrDirectory::parseReply(const QByteArray& json, quint32 id, DmrUser* out)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject())
        return false;
    const QJsonValue res = doc.object().value(QStringLiteral("results"));
    if (!res.isArray())
        return false;

    DmrUser u;
    const QJsonArray arr = res.toArray();
    if (!arr.isEmpty()) {
        const QJsonObject r = arr.first().toObject();
        const QJsonValue rid = r.contains(QStringLiteral("id"))
                                   ? r.value(QStringLiteral("id"))
                                   : r.value(QStringLiteral("radio_id"));
        const bool idOk = rid.isUndefined() || quint32(rid.toDouble()) == id
                          || quint32(rid.toString().toUInt()) == id;
        if (idOk) {
            u.callsign = clean(r.value(QStringLiteral("callsign")).toString()).toUpper();
            QString first = clean(r.value(QStringLiteral("fname")).toString());
            const QString last = clean(r.value(QStringLiteral("surname")).toString());
            u.name = clean(first + QLatin1Char(' ') + last);
            if (u.name.isEmpty())
                u.name = clean(r.value(QStringLiteral("name")).toString());
            QStringList place;
            for (const char* k : {"city", "state", "country"}) {
                const QString p = clean(r.value(QLatin1String(k)).toString());
                if (!p.isEmpty()) place << p;
            }
            u.place = place.join(QStringLiteral(", "));
        }
    }
    if (out) *out = u;
    return true;
}

void DmrDirectory::load()
{
    QFile f(cachePath());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    int n = 0;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.isEmpty()) continue;
        const QStringList p = line.split(QLatin1Char('\t'));
        if (p.size() < 5) continue;
        bool ok = false;
        const quint32 id = p[0].toUInt(&ok);
        if (!ok || id == 0) continue;
        DmrUser u;
        u.fetched  = p[1].toLongLong();
        u.callsign = p[2];
        u.name     = p[3];
        u.place    = p[4];
        if (fresh(u)) { users_.insert(id, u); ++n; }
    }
    LOG_INFO("DmrDirectory", "cache loaded: " + std::to_string(n) + " DMR IDs");
}

void DmrDirectory::save() const
{
    QDir().mkpath(QFileInfo(cachePath()).absolutePath());
    QSaveFile f(cachePath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return;

    // Newest first, so if the list is ever over the limit the oldest go.
    QList<quint32> ids = users_.keys();
    std::sort(ids.begin(), ids.end(), [this](quint32 a, quint32 b) {
        return users_.value(a).fetched > users_.value(b).fetched;
    });
    if (ids.size() > kMaxKept) ids = ids.mid(0, kMaxKept);

    for (quint32 id : ids) {
        const DmrUser u = users_.value(id);
        const QString line = QStringLiteral("%1\t%2\t%3\t%4\t%5\n")
            .arg(id).arg(u.fetched).arg(u.callsign, u.name, u.place);
        f.write(line.toUtf8());
    }
    f.commit();
}

} // namespace PiDroid
