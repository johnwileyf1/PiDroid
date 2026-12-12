// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "gui/LastHeardWidget.h"
#include <QHeaderView>
#include <QTableWidgetItem>
#include <QFont>
#include <QFontMetrics>
#include <QFont>
#include <QRegularExpression>
#include <QMouseEvent>
#include <QCursor>
#include <QPainter>
#include <QPixmap>
#include <QIcon>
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
// A small green disc with a check mark: "you have worked this station".
QIcon workedIcon()
{
    static const QIcon icon = [] {
        QPixmap pm(14, 14);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(52, 210, 123));
        p.drawEllipse(1, 1, 12, 12);
        QPen pen(QColor(8, 30, 34), 2);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen);
        p.drawLine(4, 7, 6, 9);
        p.drawLine(6, 9, 10, 5);
        p.end();
        return QIcon(pm);
    }();
    return icon;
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
    // The callsigns below are left-aligned, so the heading is too.
    horizontalHeaderItem(1)->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    verticalHeader()->setVisible(false);
    verticalHeader()->setDefaultSectionSize(26);
    // Time sizes to its text. Callsign is held to about 8 characters (longer
    // ones are elided) so a narrow screen keeps To and Dur visible; those two
    // share whatever width is left.
    horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    {
        QFont bold = font();
        bold.setBold(true);
        const int w = QFontMetrics(bold).horizontalAdvance(QStringLiteral("KK4ABCD/"));
        horizontalHeader()->resizeSection(1, w + 16);
    }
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
    callItem->setData(Qt::UserRole, c);         // the DMR ID (or call as heard)
    callItem->setData(Qt::UserRole + 2, startUtc_);     // when this row's call began
    callItem->setData(Qt::UserRole + 3, QDateTime());   // when it ended (set by refreshDuration)
    callItem->setData(Qt::UserRole + 4, isTx);
    const QString qrz = qrzCall(c);
    if (!qrz.isEmpty())
        callItem->setToolTip(tr("Click for %1: QRZ lookup, log a QSO, previous contacts").arg(qrz));
    setItem(0, 1, callItem);
    applyBadge(0);
    setItem(0, 2, mk(dest.trimmed(), txt));
    setItem(0, 3, mk("0:00", txt));
    while (rowCount() > kMaxRows) removeRow(rowCount() - 1);
    // New calls go in at the top; keep the newest one in view even if the list
    // was scrolled down earlier.
    scrollToTop();
    timer_.start();
}

void LastHeardWidget::setAlias(const QString& alias)
{
    if (!active_ || rowCount() == 0 || !item(0, 1)) return;
    QTableWidgetItem* it = item(0, 1);
    QString tip = tr("DMR ID %1, talker alias: %2").arg(curCall_, alias.trimmed());
    const QString cs = aliasCallsign(alias);
    if (!cs.isEmpty()) {
        it->setText(cs);
        it->setData(Qt::UserRole + 1, true);    // callsign came from the alias
        const QString qrz = qrzCall(cs);
        if (!qrz.isEmpty())
            tip = tr("Click for %1: QRZ lookup, log a QSO, previous contacts").arg(qrz) + QLatin1Char('\n') + tip;
    }
    it->setToolTip(tip);
    applyBadge(0);
}

void LastHeardWidget::setDirectoryInfo(const QString& dmrId, const QString& callsign,
                                       const QString& details)
{
    for (int r = 0; r < rowCount(); ++r) {
        QTableWidgetItem* it = item(r, 1);
        if (!it || it->data(Qt::UserRole).toString() != dmrId) continue;
        if (it->data(Qt::UserRole + 1).toBool()) continue;
        it->setText(callsign);
        QString tip = tr("DMR ID %1").arg(dmrId);
        if (!details.trimmed().isEmpty())
            tip += QStringLiteral(": ") + details.trimmed();
        const QString qrz = qrzCall(callsign);
        if (!qrz.isEmpty())
            tip = tr("Click for %1: QRZ lookup, log a QSO, previous contacts").arg(qrz) + QLatin1Char('\n') + tip;
        it->setToolTip(tip);
        applyBadge(r);
    }
}

QString LastHeardWidget::baseCall(const QString& raw) { return qrzCall(raw); }

void LastHeardWidget::setWorked(const QSet<QString>& worked)
{
    worked_ = worked;
    for (int r = 0; r < rowCount(); ++r) applyBadge(r);
}

void LastHeardWidget::applyBadge(int row)
{
    QTableWidgetItem* it = item(row, 1);
    if (!it) return;
    const QString shown = it->text().trimmed().toUpper();
    const QString raw = it->data(Qt::UserRole).toString().trimmed().toUpper();
    const QString base = qrzCall(shown);
    const bool isTx = it->data(Qt::UserRole + 4).toBool();
    const bool worked = !isTx && (worked_.contains(shown) || worked_.contains(raw)
                                  || (!base.isEmpty() && worked_.contains(base)));
    it->setIcon(worked ? workedIcon() : QIcon());
    if (worked && !it->toolTip().contains(tr("worked before")))
        it->setToolTip(it->toolTip() + QLatin1Char('\n') + tr("You have worked this station before (see the QSO Log)."));
}

QString LastHeardWidget::aliasCallsign(const QString& alias)
{
    const QStringList words = alias.trimmed().split(
        QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (words.isEmpty()) return QString();
    const QString first = words.first().toUpper();
    return qrzCall(first).isEmpty() ? QString() : first;
}

void LastHeardWidget::end()
{
    if (!active_) return;
    active_ = false;
    endedAt_ = QDateTime::currentDateTimeUtc();
    timer_.stop();
    refreshDuration();
}

void LastHeardWidget::clearAll()
{
    timer_.stop();
    active_ = false;
    curTx_ = false;
    curCall_.clear();
    startUtc_ = QDateTime();
    endedAt_ = QDateTime();
    setRowCount(0);
}

void LastHeardWidget::onCellClicked(int row, int column)
{
    if (column != 1 || !item(row, 1)) return;
    QTableWidgetItem* it = item(row, 1);
    const QString shown = it->text().trimmed();
    if (shown.isEmpty()) return;
    const QRect r = visualItemRect(it);
    emit callsignClicked(shown, it->data(Qt::UserRole).toString(),
                         item(row, 2) ? item(row, 2)->text() : QString(),
                         it->data(Qt::UserRole + 2).toDateTime(),
                         it->data(Qt::UserRole + 3).toDateTime(),
                         it->data(Qt::UserRole + 4).toBool(),
                         viewport()->mapToGlobal(r.bottomLeft()));
}

void LastHeardWidget::mouseMoveEvent(QMouseEvent* e)
{
    const QModelIndex ix = indexAt(e->pos());
    const bool onCall = ix.isValid() && ix.column() == 1
                        && !ix.data().toString().trimmed().isEmpty();
    viewport()->setCursor(onCall ? Qt::PointingHandCursor : Qt::ArrowCursor);
    QTableWidget::mouseMoveEvent(e);
}

void LastHeardWidget::refreshDuration()
{
    if (rowCount() == 0 || !item(0, 3)) return;
    const QDateTime stop = active_ ? QDateTime::currentDateTimeUtc() : endedAt_;
    item(0, 3)->setText(fmtDur(startUtc_.secsTo(stop)));
    if (!active_ && item(0, 1)) item(0, 1)->setData(Qt::UserRole + 3, stop);
}

} // namespace PiDroid
