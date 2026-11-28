// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "core/DoHResolver.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUrl>
#include <QNetworkRequest>
#include <QNetworkReply>

namespace PiDroid {

DoHResolver::DoHResolver(QObject* parent)
    : QObject(parent)
{
    nam_ = new QNetworkAccessManager(this);
}

DoHResolver::~DoHResolver()
{
}

void DoHResolver::resolve(const QString& hostname)
{
    // Cloudflare DoH JSON API
    QString url = QString("https://cloudflare-dns.com/dns-query?name=%1&type=A")
                      .arg(hostname);

    // FIX: brace initialization prevents vexing‑parse
    QNetworkRequest req{ QUrl(url) };
    req.setRawHeader("accept", "application/dns-json");

    QNetworkReply* reply = nam_->get(req);

    connect(reply, &QNetworkReply::finished,
            this, &DoHResolver::onReplyFinished);
}

void DoHResolver::onReplyFinished()
{
    QNetworkReply* reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply) {
        emit error("Invalid DNS reply");
        return;
    }

    QByteArray data = reply->readAll();
    reply->deleteLater();

    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isObject()) {
        emit error("Invalid DNS JSON");
        return;
    }

    QJsonObject obj = doc.object();
    if (!obj.contains("Answer")) {
        emit error("No DNS answer");
        return;
    }

    QJsonArray answers = obj["Answer"].toArray();
    for (const QJsonValue& v : answers) {
        QJsonObject ans = v.toObject();
        if (ans["type"].toInt() == 1) { // A record
            QString ip = ans["data"].toString();
            QHostAddress addr(ip);
            emit resolved(addr);
            return;
        }
    }

    emit error("No A record found");
}

} // namespace PiDroid
