// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
#include <QWidget>
#include <QIcon>
#include <QRectF>

class QPainter;

namespace PiDroid {

class LogoBadge : public QWidget
{
    Q_OBJECT
public:
    explicit LogoBadge(QWidget* parent = nullptr) : QWidget(parent) {}

    static void paintBadge(QPainter& p, const QRectF& square);
    static QIcon makeIcon(int size = 128);

    QSize sizeHint() const override { return QSize(250, 46); }
    QSize minimumSizeHint() const override { return QSize(230, 40); }

protected:
    void paintEvent(QPaintEvent*) override;
};

} // namespace PiDroid
