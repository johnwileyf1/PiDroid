// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

#include <QObject>
#include <QHostAddress>
#include <QString>
#include <QNetworkAccessManager>
#include <QNetworkReply>

namespace PiDroid {

class DoHResolver : public QObject
{
    Q_OBJECT

public:
    explicit DoHResolver(QObject* parent = nullptr);
    ~DoHResolver();

    void resolve(const QString& hostname);

signals:
    void resolved(const QHostAddress& address);
    void error(const QString& message);

private slots:
    void onReplyFinished();

private:
    QNetworkAccessManager* nam_ = nullptr;
};

} // namespace PiDroid
