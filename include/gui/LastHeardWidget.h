// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
#include <QTableWidget>
#include <QDateTime>
#include <QTimer>

namespace PiDroid {

class LastHeardWidget : public QTableWidget
{
    Q_OBJECT
public:
    explicit LastHeardWidget(QWidget* parent = nullptr);

    void begin(const QString& call, const QString& dest, bool isTx = false);
    void end();

    QSize sizeHint() const override { return QSize(330, 300); }

protected:
    void mouseMoveEvent(QMouseEvent* e) override;

private slots:
    void refreshDuration();
    void onCellClicked(int row, int column);

private:
    static constexpr int kMaxRows   = 10;
    static constexpr int kMergeSecs = 3;

    bool      active_{false};
    bool      curTx_{false};
    QString   curCall_;
    QDateTime startUtc_;
    QDateTime endedAt_;
    QTimer    timer_;
};

} // namespace PiDroid
