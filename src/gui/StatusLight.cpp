// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "gui/StatusLight.h"
#include <QPainter>

namespace PiDroid {

StatusLight::StatusLight(QWidget* parent) : QWidget(parent)
{
    blink_.setInterval(500);
    connect(&blink_, &QTimer::timeout, this, [this] { phase_ = !phase_; update(); });
}

void StatusLight::setState(State s)
{
    if (s == state_) return;
    state_ = s;
    phase_ = true;
    if (s == State::Connecting) blink_.start(); else blink_.stop();
    update();
}

void StatusLight::setText(const QString& t)
{
    if (t == text_) return;
    text_ = t;
    update();
}

void StatusLight::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    QColor c(110, 110, 110);
    if (state_ == State::Connecting) c = QColor(245, 185, 66);
    else if (state_ == State::Ok)    c = QColor(52, 210, 123);
    else if (state_ == State::Error) c = QColor(240, 82, 79);

    const QPointF ctr(13, height() / 2.0);
    const bool lit = (state_ != State::Off) && phase_;

    if (lit) {
        QColor halo = c; halo.setAlpha(60);
        p.setPen(Qt::NoPen); p.setBrush(halo);
        p.drawEllipse(ctr, 10.0, 10.0);
    }
    QColor core = lit ? c : c.darker(state_ == State::Off ? 100 : 220);
    p.setPen(QPen(core.darker(160), 1.5)); p.setBrush(core);
    p.drawEllipse(ctr, 6.0, 6.0);
    if (lit) {
        p.setPen(Qt::NoPen); p.setBrush(QColor(255, 255, 255, 90));
        p.drawEllipse(ctr + QPointF(-2, -2), 2.0, 2.0);
    }

    p.setPen(QColor(230, 244, 241));
    const QString t = fontMetrics().elidedText(text_, Qt::ElideRight, width() - 32);
    p.drawText(QRectF(30, 0, width() - 30, height()), Qt::AlignVCenter | Qt::AlignLeft, t);
}

} // namespace PiDroid
