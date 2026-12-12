// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "gui/QsoLogDialog.h"
#include "gui/ScreenFit.h"
#include "app/AppConfig.h"
#include "app/PiPaths.h"
#include "core/QsoLogStore.h"
#include "utils/LogMacros.h"

#include <QComboBox>
#include <QDateEdit>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimeEdit>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace PiDroid {

QString qsoLogPath()
{
    return PiPaths::logDir() + QStringLiteral("/qso.adi");
}

namespace {

// One form for both "New" and "Edit". Only the fields shown here are changed;
// anything else in a record (fields from other programs) is kept.
class RecordForm : public QDialog
{
public:
    RecordForm(const QString& title, const QsoRecord* existing, QWidget* parent)
        : QDialog(parent)
    {
        setWindowTitle(title);
        auto* form = new QFormLayout(this);

        call_  = new QLineEdit(this);   call_->setMaxLength(20);
        name_  = new QLineEdit(this);   name_->setMaxLength(60);
        date_  = new QDateEdit(this);   date_->setDisplayFormat("yyyy-MM-dd"); date_->setCalendarPopup(true);
        time_  = new QTimeEdit(this);   time_->setDisplayFormat("HH:mm:ss");
        dur_   = new QSpinBox(this);    dur_->setRange(0, 86400); dur_->setSuffix(tr(" s"));
        to_    = new QLineEdit(this);   to_->setMaxLength(40);
        refl_  = new QLineEdit(this);   refl_->setMaxLength(80);
        mode_  = new QComboBox(this);   mode_->addItems(QStringList() << "YSF (C4FM)" << "DMR");
        notes_ = new QLineEdit(this);   notes_->setMaxLength(200);

        form->addRow(tr("Callsign"), call_);
        form->addRow(tr("Name"), name_);
        form->addRow(tr("Date (UTC)"), date_);
        form->addRow(tr("Start (UTC)"), time_);
        form->addRow(tr("Duration"), dur_);
        form->addRow(tr("To (talkgroup)"), to_);
        form->addRow(tr("Reflector / master"), refl_);
        form->addRow(tr("Mode"), mode_);
        form->addRow(tr("Notes"), notes_);

        auto* hint = new QLabel(tr("Plain letters and numbers only: accents are removed when saved."), this);
        hint->setWordWrap(true);
        form->addRow(hint);

        auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
        form->addRow(bb);

        if (existing) {
            call_->setText(existing->call());
            name_->setText(existing->get("NAME"));
            const QDateTime on = existing->startUtc();
            const QDateTime off = existing->endUtc();
            date_->setDate(on.isValid() ? on.date() : QDate::currentDate());
            time_->setTime(on.isValid() ? on.time() : QTime(0, 0, 0));
            dur_->setValue((on.isValid() && off.isValid()) ? int(qMax<qint64>(0, on.secsTo(off))) : 0);
            to_->setText(existing->get("APP_PIDROID_TO"));
            refl_->setText(existing->get("APP_PIDROID_REFLECTOR"));
            mode_->setCurrentIndex(existing->get("SUBMODE") == QLatin1String("DMR") ? 1 : 0);
            notes_->setText(existing->get("COMMENT"));
        } else {
            const QDateTime now = QDateTime::currentDateTimeUtc();
            date_->setDate(now.date());
            time_->setTime(QTime(now.time().hour(), now.time().minute(), 0));
            mode_->setCurrentIndex(AppConfig::instance().mode() == Mode::Dmr ? 1 : 0);
        }
    }

    bool valid() const { return !call_->text().trimmed().isEmpty(); }

    // Put the form's values into 'r' (a new record, or the one being edited).
    void applyTo(QsoRecord* r, bool isNew) const
    {
        const QString me = AppConfig::instance().callsign().trimmed().toUpper();
        const QDateTime on(date_->date(), time_->time(), Qt::UTC);
        const QDateTime off = on.addSecs(dur_->value());
        const bool dmr = mode_->currentIndex() == 1;

        r->set("CALL", call_->text().trimmed().toUpper());
        r->set("NAME", name_->text());
        r->set("QSO_DATE", on.toString("yyyyMMdd"));
        r->set("TIME_ON", on.toString("HHmmss"));
        r->set("QSO_DATE_OFF", off.toString("yyyyMMdd"));
        r->set("TIME_OFF", off.toString("HHmmss"));
        r->set("MODE", "DIGITALVOICE");
        r->set("SUBMODE", dmr ? "DMR" : "C4FM");
        r->set("APP_PIDROID_TO", to_->text());
        r->set("APP_PIDROID_REFLECTOR", refl_->text());
        r->set("COMMENT", notes_->text());
        if (isNew) {
            r->set("PROP_MODE", "INTERNET");
            r->set("STATION_CALLSIGN", me);
            r->set("OPERATOR", me);
            r->set("APP_PIDROID_CONFIRMED", "Y");
            if (notes_->text().trimmed().isEmpty())
                r->set("COMMENT", QStringLiteral("PiDroid: entered by hand."));
        }
    }

private:
    QLineEdit* call_; QLineEdit* name_; QDateEdit* date_; QTimeEdit* time_;
    QSpinBox* dur_; QLineEdit* to_; QLineEdit* refl_; QComboBox* mode_; QLineEdit* notes_;
};

QString repairText(const QsoRepairReport& r)
{
    if (r.failed)
        return QObject::tr("The QSO log looks damaged, but it could not be set aside, so it was left alone.");
    return QObject::tr("The QSO log was damaged (%1). It was set aside as %2 and a new log was started with %3 readable record(s).")
        .arg(r.problem, QFileInfo(r.setAsidePath).fileName()).arg(r.recovered);
}

} // namespace

// ---------------------------------------------------------------------------
// Review dialog
// ---------------------------------------------------------------------------
QsoLogDialog::QsoLogDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("QSO Log"));
    resize(fittedSize(this, QSize(940, 480)));

    auto* lay = new QVBoxLayout(this);

    notice_ = new QLabel(this);
    notice_->setWordWrap(true);
    notice_->setStyleSheet("QLabel{color:#E8C170;}");
    notice_->hide();
    lay->addWidget(notice_);

    auto* note = new QLabel(
        tr("PiDroid logs only contacts you confirm with \"Log QSO\". Records marked "
           "\"heard\" come from earlier versions, which logged every station heard. "
           "No band is recorded (a reflector link has none): add it in TQSL's editor "
           "or your logger before signing. Double-click a record to edit it."),
        this);
    note->setWordWrap(true);
    lay->addWidget(note);

    table_ = new QTableWidget(0, 9, this);
    table_->setHorizontalHeaderLabels(QStringList()
        << tr("Date (UTC)") << tr("Start") << tr("Dur (s)") << tr("Callsign") << tr("Name")
        << tr("To") << tr("Reflector") << tr("Mode") << tr("Kind"));
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(true);
    {   // header colours, with a palette fallback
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
    auto* btnNew    = new QPushButton(tr("New..."), this);
    auto* btnEdit   = new QPushButton(tr("Edit..."), this);
    auto* btnRemove = new QPushButton(tr("Remove selected"), this);
    auto* btnAll    = new QPushButton(tr("Select all"), this);
    auto* btnClear  = new QPushButton(tr("Clear entire log..."), this);
    auto* btnFolder = new QPushButton(tr("Show file location"), this);
    auto* btnClose  = new QPushButton(tr("Close"), this);
    row->addWidget(btnNew);
    row->addWidget(btnEdit);
    row->addWidget(btnRemove);
    row->addWidget(btnAll);
    row->addWidget(btnClear);
    row->addStretch(1);
    row->addWidget(btnFolder);
    row->addWidget(btnClose);
    lay->addLayout(row);

    connect(btnNew,    &QPushButton::clicked, this, &QsoLogDialog::newRecord);
    connect(btnEdit,   &QPushButton::clicked, this, &QsoLogDialog::editSelected);
    connect(btnRemove, &QPushButton::clicked, this, &QsoLogDialog::removeSelected);
    connect(btnAll,    &QPushButton::clicked, table_, &QTableWidget::selectAll);
    connect(btnClear,  &QPushButton::clicked, this, &QsoLogDialog::clearAll);
    connect(btnFolder, &QPushButton::clicked, this, &QsoLogDialog::showFolder);
    connect(btnClose,  &QPushButton::clicked, this, &QDialog::accept);
    connect(table_, &QTableWidget::cellDoubleClicked, this, [this](int, int) { editSelected(); });

    reload();
}

void QsoLogDialog::reload()
{
    QsoParse p;
    QsoRepairReport rep;
    if (!qsoLoad(qsoLogPath(), &p, &rep)) {
        notice_->setText(tr("The QSO log could not be read."));
        notice_->show();
    } else if (rep.repaired || rep.failed) {
        notice_->setText(repairText(rep));
        notice_->show();
        LOG_WARN("QsoLog", repairText(rep).toStdString());
    } else {
        notice_->hide();
    }

    table_->setRowCount(0);
    // Newest first; column 0 remembers each row's position in the file.
    for (int i = p.records.size() - 1; i >= 0; --i) {
        const QsoRecord& r = p.records[i];
        const QDateTime on = r.startUtc();
        const QDateTime off = r.endUtc();
        QString mode = r.get("MODE");
        if (!r.get("SUBMODE").isEmpty()) mode += QLatin1Char('/') + r.get("SUBMODE");

        const int row = table_->rowCount();
        table_->insertRow(row);
        const QStringList cells = QStringList()
            << (on.isValid() ? on.toString(QStringLiteral("yyyy-MM-dd")) : r.get("QSO_DATE"))
            << (on.isValid() ? on.toString(QStringLiteral("HH:mm:ss")) : r.get("TIME_ON"))
            << ((on.isValid() && off.isValid()) ? QString::number(on.secsTo(off)) : QString())
            << r.get("CALL")
            << r.get("NAME")
            << r.get("APP_PIDROID_TO")
            << r.get("APP_PIDROID_REFLECTOR")
            << mode
            << (r.confirmed() ? tr("QSO") : tr("heard"));
        for (int c = 0; c < cells.size(); ++c) {
            auto* it = new QTableWidgetItem(cells[c]);
            if (c == 0) it->setData(Qt::UserRole, i);
            table_->setItem(row, c, it);
        }
    }
    table_->resizeColumnsToContents();
    summary_->setText(tr("%1 record(s) in %2").arg(p.records.size()).arg(qsoLogPath()));
}

void QsoLogDialog::newRecord()
{
    RecordForm form(tr("New QSO record"), nullptr, this);
    if (form.exec() != QDialog::Accepted) return;
    if (!form.valid()) {
        QMessageBox::information(this, tr("QSO Log"), tr("A callsign is needed."));
        return;
    }
    QsoRecord r;
    form.applyTo(&r, true);
    if (!qsoAppend(qsoLogPath(), r))
        QMessageBox::warning(this, tr("QSO Log"), tr("Could not write the log file."));
    reload();
}

void QsoLogDialog::editSelected()
{
    const QList<QTableWidgetSelectionRange> ranges = table_->selectedRanges();
    if (ranges.isEmpty()) {
        QMessageBox::information(this, tr("QSO Log"), tr("Select a record to edit."));
        return;
    }
    QTableWidgetItem* it = table_->item(ranges.first().topRow(), 0);
    if (!it) return;
    const int idx = it->data(Qt::UserRole).toInt();

    QsoParse p;
    if (!qsoLoad(qsoLogPath(), &p) || idx < 0 || idx >= p.records.size()) { reload(); return; }

    RecordForm form(tr("Edit QSO record"), &p.records[idx], this);
    if (form.exec() != QDialog::Accepted) return;
    if (!form.valid()) {
        QMessageBox::information(this, tr("QSO Log"), tr("A callsign is needed."));
        return;
    }
    form.applyTo(&p.records[idx], false);
    if (!qsoWriteAll(qsoLogPath(), p.header, p.records))
        QMessageBox::warning(this, tr("QSO Log"), tr("Could not write the log file."));
    reload();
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

    QsoParse p;
    if (!qsoLoad(qsoLogPath(), &p)) return;
    QList<QsoRecord> keep;
    for (int i = 0; i < p.records.size(); ++i)
        if (!drop.contains(i)) keep.append(p.records[i]);
    if (!qsoWriteAll(qsoLogPath(), p.header, keep))
        QMessageBox::warning(this, tr("QSO Log"), tr("Could not write the log file."));
    reload();
}

void QsoLogDialog::clearAll()
{
    QsoParse p;
    if (!qsoLoad(qsoLogPath(), &p)) return;
    if (p.records.isEmpty()) {
        QMessageBox::information(this, tr("QSO Log"), tr("The log is already empty."));
        return;
    }
    if (QMessageBox::question(this, tr("Clear entire log"),
            tr("Clear all %1 record(s)?\n\nThe present file is kept as qso.adi.bak "
               "(any older .bak is replaced), and a new empty log is started.")
                .arg(p.records.size()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    if (!qsoClear(qsoLogPath()))
        QMessageBox::warning(this, tr("QSO Log"), tr("Could not clear the log file."));
    reload();
}

void QsoLogDialog::showFolder()
{
    QDesktopServices::openUrl(
        QUrl::fromLocalFile(QFileInfo(qsoLogPath()).absolutePath()));
}

} // namespace PiDroid
