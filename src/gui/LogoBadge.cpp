// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "gui/LogoBadge.h"
#include <QPainter>
#include <QPixmap>
#include <QFont>
#include <cmath>

namespace PiDroid {

void LogoBadge::paintBadge(QPainter& p, const QRectF& r)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.translate(r.topLeft());
    const qreal s = r.width() / 160.0;
    p.scale(s, s);

    const QColor teal(45, 212, 191), red(240, 82, 79), face(15, 42, 48), lite(230, 244, 241);
    const QPointF c(80, 105);

    p.setBrush(face);
    p.setPen(QPen(teal, 2.5));
    p.drawRoundedRect(QRectF(1.25, 1.25, 157.5, 157.5), 32, 32);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(30, 74, 82), 1.5));
    p.drawRoundedRect(QRectF(9, 9, 142, 142), 25, 25);

    const QRectF a(c.x() - 54, c.y() - 54, 108, 108);
    QPen pen(QColor(39, 71, 77), 7);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen); p.drawArc(a, 210 * 16, -240 * 16);
    pen.setColor(teal); p.setPen(pen); p.drawArc(a, 210 * 16, -150 * 16);
    pen.setColor(red);  p.setPen(pen); p.drawArc(a, 60 * 16, -90 * 16);

    for (int i = 0; i < 9; ++i) {
        const qreal ang = (210 - 30 * i) * M_PI / 180.0;
        p.setPen(QPen(i >= 6 ? red : QColor(92, 138, 144), 2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(c.x() + 60 * std::cos(ang), c.y() - 60 * std::sin(ang)),
                   QPointF(c.x() + 65 * std::cos(ang), c.y() - 65 * std::sin(ang)));
    }

    p.setPen(QPen(lite, 3.5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c, QPointF(92.5, 58.5));
    p.setBrush(face); p.setPen(QPen(teal, 2));
    p.drawEllipse(c, 9.0, 9.0);
    p.setBrush(lite); p.setPen(Qt::NoPen);
    p.drawEllipse(c, 4.0, 4.0);

    p.setBrush(QColor(52, 210, 123)); p.drawEllipse(QPointF(58, 135), 3.5, 3.5);
    p.setBrush(red);                  p.drawEllipse(QPointF(102, 135), 3.5, 3.5);

    QFont f; f.setPixelSize(20); f.setBold(true);
    p.setFont(f); p.setPen(teal);
    p.drawText(QRectF(0, 137, 160, 22), Qt::AlignCenter, QString::fromUtf8("\xCF\x80"));
    p.restore();
}

QIcon LogoBadge::makeIcon(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    paintBadge(p, QRectF(0, 0, size, size));
    p.end();
    return QIcon(pm);
}

void LogoBadge::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal h = height() - 4;
    paintBadge(p, QRectF(2, 2, h, h));

    const qreal x = h + 12;
    QFont f; f.setPixelSize(int(h * 0.46)); f.setBold(true);
    p.setFont(f);
    p.setPen(QColor(20, 168, 154));
    p.drawText(QPointF(x, h * 0.58), "Pi");
    const int pw = QFontMetrics(f).horizontalAdvance("Pi");
    p.setPen(QColor(230, 244, 241));
    p.drawText(QPointF(x + pw, h * 0.58), "Droid");

    QFont s; s.setPixelSize(11);
    p.setFont(s); p.setPen(QColor(127, 163, 168));
    p.drawText(QPointF(x, h * 0.58 + 15), "By K5GDE and N5RWK");
}

} // namespace PiDroid
