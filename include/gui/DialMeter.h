// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
#include <QWidget>
#include <QTimer>
#include <QElapsedTimer>

namespace PiDroid {

class DialMeter : public QWidget
{
    Q_OBJECT
public:
    enum class Mode { Idle, Rx, Tx };

    explicit DialMeter(QWidget* parent = nullptr);

    void setMode(Mode m);
    Mode mode() const { return mode_; }
    void setLevelDbfs(float db);
    void reset();

    QSize sizeHint() const override { return QSize(320, 240); }
    QSize minimumSizeHint() const override { return QSize(200, 150); }

protected:
    void paintEvent(QPaintEvent*) override;

private slots:
    void tick();

private:
    static constexpr float kMinDb = -60.0f;
    static constexpr float kMaxDb = 0.0f;

    Mode  mode_{Mode::Idle};
    float target_{0}, needle_{0}, peak_{0}, lastDb_{-60};
    qint64 peakHoldUntil_{0}, lastReadingMs_{0}, clipUntil_{0};
    float lastNeedle_{-1}, lastPeak_{-1};
    Mode lastMode_{Mode::Idle};
    bool lastClip_{false};
    QTimer timer_;
    QElapsedTimer clock_;
};

} // namespace PiDroid
