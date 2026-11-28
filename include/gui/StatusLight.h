// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
#include <QWidget>
#include <QString>
#include <QTimer>

namespace PiDroid {

class StatusLight : public QWidget
{
    Q_OBJECT
public:
    enum class State { Off, Connecting, Ok, Error };

    explicit StatusLight(QWidget* parent = nullptr);

    void  setState(State s);
    State state() const { return state_; }
    void  setText(const QString& t);

    QSize sizeHint() const override { return QSize(170, 26); }
    QSize minimumSizeHint() const override { return QSize(90, 22); }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    State   state_{State::Off};
    QString text_;
    QTimer  blink_;
    bool    phase_{true};
};

} // namespace PiDroid
