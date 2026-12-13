// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "gui/DialMeter.h"
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>

namespace PiDroid {

DialMeter::DialMeter(QWidget* parent) : QWidget(parent)
{
    clock_.start();
    timer_.setInterval(33);
    connect(&timer_, &QTimer::timeout, this, &DialMeter::tick);
    timer_.start();
}

void DialMeter::setMode(Mode m)
{
    if (m == mode_) return;
    mode_ = m;
    if (m == Mode::Idle) target_ = 0;
    lastReadingMs_ = clock_.elapsed();
    update();
}

void DialMeter::setLevelDbfs(float db)
{
    lastDb_ = db;
    target_ = std::min(1.0f, std::max(0.0f, (db - kMinDb) / (kMaxDb - kMinDb)));
    lastReadingMs_ = clock_.elapsed();
    if (db > -1.0f) clipUntil_ = lastReadingMs_ + 800;
}

void DialMeter::reset()
{
    target_ = needle_ = peak_ = 0;
    lastDb_ = kMinDb;
    clipUntil_ = 0;
    update();
}

void DialMeter::tick()
{
    const qint64 now = clock_.elapsed();
    if (mode_ == Mode::Rx && now - lastReadingMs_ > 500) setMode(Mode::Idle);

    const float t = (mode_ == Mode::Idle) ? 0.0f : target_;
    needle_ += (t - needle_) * (t > needle_ ? 0.40f : 0.14f);

    if (needle_ >= peak_) { peak_ = needle_; peakHoldUntil_ = now + 700; }
    else if (now > peakHoldUntil_) peak_ = std::max(needle_, peak_ - 0.012f);
    const bool clipOn = now < clipUntil_;
    if (std::fabs(needle_ - lastNeedle_) > 0.002f || std::fabs(peak_ - lastPeak_) > 0.002f
        || mode_ != lastMode_ || clipOn != lastClip_) {
        lastNeedle_ = needle_; lastPeak_ = peak_; lastMode_ = mode_; lastClip_ = clipOn;
        update();
    }
}

void DialMeter::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor glow = mode_ == Mode::Tx ? QColor(240, 82, 79)
                      : mode_ == Mode::Rx ? QColor(52, 210, 123)
                                          : QColor(45, 212, 191);
    const bool lit = mode_ != Mode::Idle;
    const QRectF full = QRectF(rect()).adjusted(1, 1, -1, -1);

    p.setPen(QPen(QColor(30, 74, 82), 1.5));
    p.setBrush(QColor(15, 36, 41));
    p.drawRoundedRect(full, 14, 14);
    QPainterPath clip; clip.addRoundedRect(full, 14, 14);
    p.setClipPath(clip);

    const qreal R = std::max<qreal>(40, std::min((width() - 44) / 2.0, (height() - 36) / 1.8));
    const QPointF c(width() / 2.0, 22 + R);

    QRadialGradient g(c, R * 1.25);
    QColor g0 = glow; g0.setAlphaF(lit ? 0.25 + 0.55 * needle_ : 0.10);
    QColor g1 = glow; g1.setAlphaF(0.0);
    g.setColorAt(0, g0); g.setColorAt(1, g1);
    p.setPen(Qt::NoPen); p.setBrush(g);
    p.drawEllipse(c, R * 1.25, R * 1.25);

    const qreal rt = R * 0.80;
    const QRectF tr(c.x() - rt, c.y() - rt, 2 * rt, 2 * rt);
    QPen pen(QColor(39, 71, 77), R * 0.06);
    pen.setCapStyle(Qt::FlatCap);
    p.setBrush(Qt::NoBrush);
    p.setPen(pen);  p.drawArc(tr, 210 * 16, -240 * 16);
    pen.setColor(QColor(120, 40, 42)); p.setPen(pen);
    p.drawArc(tr, -6 * 16, -24 * 16);

    if (needle_ > 0.005f) {
        pen.setColor(glow); p.setPen(pen);
        p.drawArc(tr, 210 * 16, int(-240.0 * 16 * needle_));
    }

    QFont lf; lf.setPixelSize(std::max(10, int(R * 0.11)));
    p.setFont(lf);
    for (int db = -60; db <= 0; db += 6) {
        const bool major = (db % 12 == 0);
        const double ang = (210.0 - 240.0 * (db + 60) / 60.0) * M_PI / 180.0;
        const qreal r0 = R * 0.90, r1 = R * (major ? 1.00 : 0.95);
        p.setPen(QPen(db >= -6 ? QColor(240, 82, 79) : QColor(92, 138, 144), major ? 2 : 1));
        p.drawLine(QPointF(c.x() + r0 * std::cos(ang), c.y() - r0 * std::sin(ang)),
                   QPointF(c.x() + r1 * std::cos(ang), c.y() - r1 * std::sin(ang)));
        if (major) {
            const qreal rl = R * 1.13;
            p.setPen(QColor(127, 163, 168));
            p.drawText(QRectF(c.x() + rl * std::cos(ang) - 18, c.y() - rl * std::sin(ang) - 8, 36, 16),
                       Qt::AlignCenter, QString::number(db));
        }
    }

    if (mode_ == Mode::Tx && std::isfinite(markDb_)) {
        // Where the ALC is trying to hold the speech level.
        const double ma = (210.0 - 240.0 * (markDb_ - kMinDb) / (kMaxDb - kMinDb)) * M_PI / 180.0;
        p.setPen(QPen(QColor(245, 185, 66), std::max<qreal>(2.5, R * 0.03), Qt::SolidLine, Qt::FlatCap));
        p.drawLine(QPointF(c.x() + R * 0.72 * std::cos(ma), c.y() - R * 0.72 * std::sin(ma)),
                   QPointF(c.x() + R * 0.89 * std::cos(ma), c.y() - R * 0.89 * std::sin(ma)));
    }

    const double pa = (210.0 - 240.0 * peak_) * M_PI / 180.0;
    p.setPen(QPen(Qt::white, 2, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(c.x() + R * 0.70 * std::cos(pa), c.y() - R * 0.70 * std::sin(pa)),
               QPointF(c.x() + R * 0.77 * std::cos(pa), c.y() - R * 0.77 * std::sin(pa)));

    const double na = (210.0 - 240.0 * needle_) * M_PI / 180.0;
    p.setPen(QPen(QColor(230, 244, 241), std::max<qreal>(2, R * 0.035), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c, QPointF(c.x() + R * 0.76 * std::cos(na), c.y() - R * 0.76 * std::sin(na)));
    p.setPen(QPen(glow, 2)); p.setBrush(QColor(15, 36, 41));
    p.drawEllipse(c, R * 0.07, R * 0.07);

    QFont mf; mf.setPixelSize(std::max(12, int(R * 0.22))); mf.setBold(true);
    p.setFont(mf);
    p.setPen(lit ? glow : QColor(110, 140, 145));
    p.drawText(QRectF(c.x() - R, c.y() + R * 0.22, 2 * R, R * 0.30), Qt::AlignCenter,
               mode_ == Mode::Tx ? "TX" : mode_ == Mode::Rx ? "RX" : "IDLE");

    QFont df; df.setPixelSize(std::max(10, int(R * 0.11)));
    p.setFont(df); p.setPen(QColor(127, 163, 168));
    p.drawText(QRectF(c.x() - R, c.y() + R * 0.55, 2 * R, R * 0.22), Qt::AlignCenter,
               lit ? QString::number(int(std::lround(lastDb_))) + " dBFS" : QString("-- dBFS"));

    const bool clipOn = clock_.elapsed() < clipUntil_;
    p.setPen(Qt::NoPen);
    p.setBrush(clipOn ? QColor(240, 82, 79) : QColor(60, 30, 32));
    p.drawEllipse(QPointF(width() - 18, 16), 4.5, 4.5);
    p.setFont(df); p.setPen(QColor(127, 163, 168));
    p.drawText(QRectF(width() - 60, 8, 34, 16), Qt::AlignRight | Qt::AlignVCenter, "CLIP");
}

} // namespace PiDroid
