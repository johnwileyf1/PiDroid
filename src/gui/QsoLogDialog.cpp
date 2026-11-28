// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "gui/QsoLogDialog.h"
#include "app/Version.h"
#include "utils/LogMacros.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QList>
#include <QMap>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace PiDroid {

namespace {

struct AdifRecord
{
    QMap<QString, QString> f;   // lower-case field name -> value
    QByteArray             raw; // the record exactly as stored, up to <EOR>
};

QByteArray headerBytes()
{
    QByteArray h = "PiDroid QSO log (ADIF)\n";
    auto add = [&h](const char* name, const QByteArray& v) {
        h += "<" + QByteArray(name) + ":" + QByteArray::number(v.size()) + ">" + v + " ";
    };
    add("ADIF_VER", "3.1.4");
    add("PROGRAMID", "PiDroid");
    add("PROGRAMVERSION", QByteArray(PIDROID_VERSION));
    h += "<EOH>\n";
    return h;
}

// Minimal ADIF reader: <name:len[:type]>value ... <EOR>. Lengths are bytes.
void parseAdif(const QByteArray& d, QByteArray* header, QList<AdifRecord>* recs)
{
    int pos = 0;
    int recStart = 0;
    AdifRecord cur;
    while (true) {
        const int lt = d.indexOf('<', pos);
        if (lt < 0) break;
        const int gt = d.indexOf('>', lt);
        if (gt < 0) break;
        const QList<QByteArray> parts = d.mid(lt + 1, gt - lt - 1).split(':');
        const QByteArray name = parts.value(0).trimmed().toLower();
        pos = gt + 1;

        if (name == "eoh") {
            *header = d.left(pos);
            recStart = pos;
            cur = AdifRecord();
            continue;
        }
        if (name == "eor") {
            cur.raw = d.mid(recStart, pos - recStart).trimmed();
            recs->append(cur);
            cur = AdifRecord();
            recStart = pos;
            continue;
        }
        const int len = parts.value(1).toInt();
        if (len > 0 && pos + len <= d.size()) {
            cur.f.insert(QString::fromLatin1(name), QString::fromUtf8(d.mid(pos, len)));
            pos += len;
        }
    }
}

bool loadLog(QByteArray* header, QList<AdifRecord>* recs)
{
    QFile f(qsoLogPath());
    if (!f.open(QIODevice::ReadOnly)) return false;
    parseAdif(f.readAll(), header, recs);
    if (header->isEmpty()) *header = headerBytes();
    return true;
}

} // namespace

QString qsoLogPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
           + QStringLiteral("/pidroid/qso.adi");
}

void appendQsoRecord(const QString& myCall,
                     const QString& heardCall,
                     const QString& dest,
                     const QString& reflector,
                     const QDateTime& startUtc,
                     const QDateTime& endUtc)
{
    if (qEnvironmentVariableIsSet("PIDROID_QSO_LOG")
        && qEnvironmentVariableIntValue("PIDROID_QSO_LOG") == 0)
        return;

    static bool warned = false;

    QByteArray rec;
    auto add = [&rec](const char* name, QString v) {
        v.replace(QLatin1Char('\n'), QLatin1Char(' '));
        v.replace(QLatin1Char('\r'), QLatin1Char(' '));
        v = v.trimmed();
        if (v.isEmpty()) return;
        const QByteArray b = v.toUtf8();
        rec += "<" + QByteArray(name) + ":" + QByteArray::number(b.size()) + ">" + b + " ";
    };

    const QString refl = reflector.isEmpty() ? QStringLiteral("-") : reflector;
    add("CALL", heardCall);
    add("QSO_DATE", startUtc.toString(QStringLiteral("yyyyMMdd")));
    add("TIME_ON", startUtc.toString(QStringLiteral("HHmmss")));
    add("QSO_DATE_OFF", endUtc.toString(QStringLiteral("yyyyMMdd")));
    add("TIME_OFF", endUtc.toString(QStringLiteral("HHmmss")));
    add("MODE", QStringLiteral("DIGITALVOICE"));
    add("SUBMODE", QStringLiteral("C4FM"));
    add("PROP_MODE", QStringLiteral("INTERNET"));
    add("STATION_CALLSIGN", myCall);
    add("OPERATOR", myCall);
    add("COMMENT", QStringLiteral("PiDroid: heard on YSF reflector %1. "
                                  "Verify two-way before submitting.").arg(refl));
    add("APP_PIDROID_REFLECTOR", refl);
    add("APP_PIDROID_TO", dest);
    rec += "<EOR>\n";

    QDir().mkpath(QFileInfo(qsoLogPath()).absolutePath());
    QFile f(qsoLogPath());
    const bool isNew = !f.exists() || f.size() == 0;
    if (!f.open(QIODevice::Append)) {
        if (!warned) {
            warned = true;
            LOG_WARN("QsoLog", "cannot open " + f.fileName().toStdString()
                                   + " -- QSO logging disabled for this run");
        }
        return;
    }
    if (isNew) f.write(headerBytes());
    f.write(rec);
    f.flush();
}

// ---------------------------------------------------------------------------
// Review dialog
// ---------------------------------------------------------------------------
QsoLogDialog::QsoLogDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("QSO Log"));
    resize(860, 460);

    auto* lay = new QVBoxLayout(this);

    auto* note = new QLabel(
        tr("These are stations PiDroid heard on the reflector, not confirmed "
           "two-way contacts. Remove any you did not actually work before "
           "submitting to LoTW. No band is recorded (a reflector link has "
           "none): add it in TQSL's editor or your logger before signing."),
        this);
    note->setWordWrap(true);
    lay->addWidget(note);

    table_ = new QTableWidget(0, 7, this);
    table_->setHorizontalHeaderLabels(QStringList()
        << tr("Date (UTC)") << tr("Start") << tr("Dur (s)") << tr("Callsign")
        << tr("To") << tr("Reflector") << tr("Mode"));
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->setStyleSheet("QHeaderView::section{background:#112A31;color:#7FA3A8;"
                          "border:none;padding:4px;}");
    {   // also style the header itself, with a palette fallback
        QHeaderView* hh = table_->horizontalHeader();
        hh->setHighlightSections(false);
        hh->setStyleSheet("QHeaderView{background-color:#112A31;}"
                          "QHeaderView::section{background-color:#112A31;color:#7FA3A8;"
                          "border:none;padding:4px;}");
        QPalette pal = hh->palette();
        pal.setColor(QPalette::Button, QColor("#112A31"));
        pal.setColor(QPalette::Window, QColor("#112A31"));
        pal.setColor(QPalette::ButtonText, QColor("#7FA3A8"));
        hh->setPalette(pal);
    }
    lay->addWidget(table_, 1);

    summary_ = new QLabel(this);
    lay->addWidget(summary_);

    auto* row = new QHBoxLayout;
    auto* btnRemove = new QPushButton(tr("Remove selected"), this);
    auto* btnFolder = new QPushButton(tr("Show file location"), this);
    auto* btnClose  = new QPushButton(tr("Close"), this);
    row->addWidget(btnRemove);
    row->addWidget(btnFolder);
    row->addStretch(1);
    row->addWidget(btnClose);
    lay->addLayout(row);

    connect(btnRemove, &QPushButton::clicked, this, &QsoLogDialog::removeSelected);
    connect(btnFolder, &QPushButton::clicked, this, &QsoLogDialog::showFolder);
    connect(btnClose,  &QPushButton::clicked, this, &QDialog::accept);

    reload();
}

void QsoLogDialog::reload()
{
    QByteArray header;
    QList<AdifRecord> recs;
    loadLog(&header, &recs);

    table_->setRowCount(0);
    // Newest first; column 0 remembers each row's position in the file.
    for (int i = recs.size() - 1; i >= 0; --i) {
        const QMap<QString, QString>& f = recs[i].f;
        const QDateTime on  = QDateTime::fromString(
            f.value("qso_date") + f.value("time_on"), QStringLiteral("yyyyMMddHHmmss"));
        const QDateTime off = QDateTime::fromString(
            f.value("qso_date_off") + f.value("time_off"), QStringLiteral("yyyyMMddHHmmss"));
        QString mode = f.value("mode");
        if (!f.value("submode").isEmpty()) mode += QLatin1Char('/') + f.value("submode");

        const int r = table_->rowCount();
        table_->insertRow(r);
        const QStringList cells = QStringList()
            << (on.isValid() ? on.toString(QStringLiteral("yyyy-MM-dd")) : f.value("qso_date"))
            << (on.isValid() ? on.toString(QStringLiteral("HH:mm:ss")) : f.value("time_on"))
            << ((on.isValid() && off.isValid()) ? QString::number(on.secsTo(off)) : QString())
            << f.value("call")
            << f.value("app_pidroid_to")
            << f.value("app_pidroid_reflector")
            << mode;
        for (int c = 0; c < cells.size(); ++c) {
            auto* it = new QTableWidgetItem(cells[c]);
            if (c == 0) it->setData(Qt::UserRole, i);
            table_->setItem(r, c, it);
        }
    }
    table_->resizeColumnsToContents();
    summary_->setText(tr("%1 record(s) in %2").arg(recs.size()).arg(qsoLogPath()));
}

void QsoLogDialog::removeSelected()
{
    QSet<int> drop;
    const QList<QTableWidgetSelectionRange> ranges = table_->selectedRanges();
    for (const QTableWidgetSelectionRange& rg : ranges)
        for (int r = rg.topRow(); r <= rg.bottomRow(); ++r)
            if (QTableWidgetItem* it = table_->item(r, 0))
                drop.insert(it->data(Qt::UserRole).toInt());
    if (drop.isEmpty()) return;

    if (QMessageBox::question(this, tr("Remove records"),
            tr("Remove %1 selected record(s) from the log file?").arg(drop.size()))
        != QMessageBox::Yes)
        return;

    QByteArray header;
    QList<AdifRecord> recs;
    if (!loadLog(&header, &recs)) return;

    QSaveFile out(qsoLogPath());
    if (!out.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, tr("QSO Log"), tr("Could not write the log file."));
        return;
    }
    out.write(header);
    if (!header.endsWith('\n')) out.write("\n");
    for (int i = 0; i < recs.size(); ++i)
        if (!drop.contains(i)) {
            out.write(recs[i].raw);
            out.write("\n");
        }
    if (!out.commit())
        QMessageBox::warning(this, tr("QSO Log"), tr("Could not write the log file."));
    reload();
}

void QsoLogDialog::showFolder()
{
    QDesktopServices::openUrl(
        QUrl::fromLocalFile(QFileInfo(qsoLogPath()).absolutePath()));
}

} // namespace PiDroid
