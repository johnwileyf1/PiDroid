// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
#include <QTableWidget>
#include <QDateTime>
#include <QTimer>
#include <QSet>
#include <QPoint>

namespace PiDroid {

class LastHeardWidget : public QTableWidget
{
    Q_OBJECT
public:
    explicit LastHeardWidget(QWidget* parent = nullptr);

    void begin(const QString& call, const QString& dest, bool isTx = false);
    void end();
    // Empty the list (a mode switch starts a fresh list).
    void clearAll();

    // DMR: the current speaker's talker alias. If it starts with a callsign
    // that callsign replaces the DMR ID in the row (the ID stays in the
    // tooltip); otherwise the ID stays and the alias goes in the tooltip.
    void setAlias(const QString& alias);
    // DMR: the callsign found for a DMR ID on RadioID.net. Fills in every
    // row for that ID (the call may be over by the time the answer comes);
    // a callsign already taken from a talker alias is left alone.
    void setDirectoryInfo(const QString& dmrId, const QString& callsign,
                          const QString& details);
    // The callsign at the start of an alias, upper case, or empty if the
    // first word is not callsign-shaped (for example a first name).
    static QString aliasCallsign(const QString& alias);
    // The base callsign for QRZ and the log ("VE3/K5GDE-1" gives K5GDE), upper
    // case, or empty if the text is not callsign-shaped (a DMR ID, "unknown").
    static QString baseCall(const QString& raw);

    // Calls and DMR IDs (upper case) with a confirmed contact in the log. A
    // small badge is drawn on those rows.
    void setWorked(const QSet<QString>& worked);

    QSize sizeHint() const override { return QSize(330, 300); }

signals:
    // A callsign was clicked. 'shown' is the text in the row, 'rawId' the DMR ID
    // (or the call as heard); the times are UTC; endUtc is invalid while the
    // call is still going.
    void callsignClicked(const QString& shown, const QString& rawId,
                         const QString& dest, const QDateTime& startUtc,
                         const QDateTime& endUtc, bool isTx, const QPoint& globalPos);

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
    QSet<QString> worked_;
    void applyBadge(int row);
};

} // namespace PiDroid
