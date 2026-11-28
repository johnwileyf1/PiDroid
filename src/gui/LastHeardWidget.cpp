// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "gui/LastHeardWidget.h"
#include <QHeaderView>
#include <QTableWidgetItem>
#include <QFont>
#include <QDesktopServices>
#include <QUrl>
#include <QRegularExpression>
#include <QMouseEvent>
#include <QCursor>
#include "utils/LogMacros.h"

namespace PiDroid {

namespace {
QTableWidgetItem* mk(const QString& t, const QColor& c, bool bold = false)
{
    auto* it = new QTableWidgetItem(t);
    it->setFlags(Qt::ItemIsEnabled);
    it->setForeground(c);
    if (bold) { QFont f = it->font(); f.setBold(true); it->setFont(f); }
    return it;
}
// Reduce a heard callsign to the base call QRZ knows: drop "-1" style
// suffixes, then keep the longest "/" segment (VE3/K5GDE and K5GDE/P both give
// K5GDE). Returns an empty string if the result is not callsign-shaped.
QString qrzCall(const QString& raw)
{
    QString s = raw.trimmed().toUpper();
    const int dash = s.indexOf(QLatin1Char('-'));
    if (dash > 0) s = s.left(dash);
    const int sp = s.indexOf(QLatin1Char(' '));
    if (sp > 0) s = s.left(sp);

    QString best;
    const QStringList parts = s.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString& p : parts)
        if (p.size() > best.size()) best = p;

    static const QRegularExpression shape(QStringLiteral("^[A-Z0-9]{3,10}$"));
    if (!shape.match(best).hasMatch()) return QString();

    bool digit = false, alpha = false;
    for (const QChar ch : best) {
        if (ch.isDigit()) digit = true;
        else if (ch.isLetter()) alpha = true;
    }
    return (digit && alpha) ? best : QString();
}

QString fmtDur(qint64 s)
{
    return QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}
} // namespace

LastHeardWidget::LastHeardWidget(QWidget* parent) : QTableWidget(0, 4, parent)
{
    setHorizontalHeaderLabels(QStringList() << tr("Time") << tr("Callsign") << tr("To") << tr("Dur"));
    verticalHeader()->setVisible(false);
    verticalHeader()->setDefaultSectionSize(26);
    horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    horizontalHeader()->setHighlightSections(false);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setSelectionMode(QAbstractItemView::NoSelection);
    setFocusPolicy(Qt::NoFocus);
    setShowGrid(false);
    setStyleSheet("QHeaderView::section{background:#112A31;color:#7FA3A8;border:none;padding:4px;}"
                  "QTableWidget{border:none;background:transparent;}");
    setMouseTracking(true);
    viewport()->setMouseTracking(true);
    connect(this, &QTableWidget::cellClicked, this, &LastHeardWidget::onCellClicked);
    timer_.setInterval(1000);
    connect(&timer_, &QTimer::timeout, this, &LastHeardWidget::refreshDuration);
}

void LastHeardWidget::begin(const QString& call, const QString& dest, bool isTx)
{
    const QString c = call.trimmed();
    if (c.isEmpty()) return;
    const QDateTime now = QDateTime::currentDateTimeUtc();

    if (active_) {
        if (c == curCall_) return;
        end();
    }
    if (rowCount() > 0 && c == curCall_ && isTx == curTx_ && endedAt_.isValid()
        && endedAt_.secsTo(now) <= kMergeSecs) {
        active_ = true;
        timer_.start();
        return;
    }

    active_ = true;
    curCall_ = c;
    curTx_ = isTx;
    startUtc_ = now;

    const QColor hot = isTx ? QColor(240, 82, 79) : QColor(52, 210, 123);
    const QColor txt(200, 220, 222);
    insertRow(0);
    setItem(0, 0, mk(now.toString("HH:mm:ss"), txt));
    auto* callItem = mk(c, hot, true);
    const QString qrz = qrzCall(c);
    if (!qrz.isEmpty())
        callItem->setToolTip(tr("Open %1 on QRZ.com").arg(qrz));
    setItem(0, 1, callItem);
    setItem(0, 2, mk(dest.trimmed(), txt));
    setItem(0, 3, mk("0:00", txt));
    while (rowCount() > kMaxRows) removeRow(rowCount() - 1);
    timer_.start();
}

void LastHeardWidget::end()
{
    if (!active_) return;
    active_ = false;
    endedAt_ = QDateTime::currentDateTimeUtc();
    timer_.stop();
    refreshDuration();
}

void LastHeardWidget::onCellClicked(int row, int column)
{
    if (column != 1 || !item(row, 1)) return;
    const QString call = qrzCall(item(row, 1)->text());
    if (call.isEmpty()) return;

    const QUrl url(QStringLiteral("https://www.qrz.com/db/") + call);
    if (QDesktopServices::openUrl(url))
        LOG_INFO("LastHeard", "opened QRZ page for " + call.toStdString());
    else
        LOG_WARN("LastHeard", "could not open browser for " + call.toStdString());
}

void LastHeardWidget::mouseMoveEvent(QMouseEvent* e)
{
    const QModelIndex ix = indexAt(e->pos());
    const bool onCall = ix.isValid() && ix.column() == 1
                        && !qrzCall(ix.data().toString()).isEmpty();
    viewport()->setCursor(onCall ? Qt::PointingHandCursor : Qt::ArrowCursor);
    QTableWidget::mouseMoveEvent(e);
}

void LastHeardWidget::refreshDuration()
{
    if (rowCount() == 0 || !item(0, 3)) return;
    const QDateTime stop = active_ ? QDateTime::currentDateTimeUtc() : endedAt_;
    item(0, 3)->setText(fmtDur(startUtc_.secsTo(stop)));
}

} // namespace PiDroid
