// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

// include/core/QsoLogStore.h
//
// The ADIF QSO log (qso.adi), without any GUI. Qt Core only, so it is unit
// tested on its own (tests/test_qso_log_store.cpp).
//
// What it does:
//   * reads ADIF strictly (lengths are bytes) and says whether the file is
//     sound; a file with a cut-off or garbled record is "damaged";
//   * repairs a damaged file: the damaged file is SET ASIDE first (renamed,
//     never overwritten, never deleted), then a new qso.adi is written from
//     whatever records could be read, or an empty one if none could;
//   * adds, edits, removes and clears records; every rewrite goes to a
//     temporary file that is renamed into place (QSaveFile); "clear" keeps the
//     old file as qso.adi.bak;
//   * keeps every field plain ASCII (ADIF's ordinary fields are ASCII only);
//   * answers the questions the main window asks: has this station already
//     been logged today, have I worked it before, should the prompt appear.
//
// Only contacts the operator confirmed are logged by PiDroid. New records
// carry APP_PIDROID_CONFIRMED=Y; records from earlier versions do not, and
// show as "heard".

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QList>
#include <QPair>
#include <QSet>
#include <QString>

namespace PiDroid {

// Plain ASCII for an ADIF field: accents removed, a few typographic marks
// mapped (the middle dot and dashes become "-"), anything else non-ASCII
// becomes "?", control characters and runs of spaces collapse to one space.
QString qsoAscii(const QString& s);

// One ADIF record. Fields keep their file order, so a record that is edited
// keeps any fields PiDroid does not know. A record that was read from the file
// and not changed is written back byte for byte.
class QsoRecord
{
public:
    QString get(const char* name) const;        // "" if absent; name is case-insensitive
    bool    has(const char* name) const;
    void    set(const char* name, const QString& value);   // value goes through qsoAscii; "" removes the field

    bool      confirmed() const { return get("APP_PIDROID_CONFIRMED") == QLatin1String("Y"); }
    QString   call()      const { return get("CALL").toUpper(); }
    QString   dmrId()     const { return get("APP_PIDROID_DMRID"); }
    QDateTime startUtc()  const;                // invalid if the fields are missing
    QDateTime endUtc()    const;

    // "<NAME:len>value ... <EOR>" (no newline).
    QByteArray toAdif() const;

    // For the reader only: add a field exactly as read, and keep the record's
    // original bytes so an unchanged record is written back unchanged.
    void addFieldAsRead(const QByteArray& upperName, const QByteArray& value);
    void setRaw(const QByteArray& raw) { raw_ = raw; }

private:
    QList<QPair<QByteArray, QByteArray>> fields_;   // name (upper case), value bytes
    QByteArray raw_;                                // as read, "" once changed
};

struct QsoParse
{
    QByteArray        header;           // through <EOH>, ends with a newline; "" if the file had none
    QList<QsoRecord>  records;          // every record read completely
    bool              ok = true;        // false: the file is damaged
    int               badRecords = 0;   // records that could not be read (cut off, garbled)
    QString           problem;          // plain text of the first problem found
};

// Read ADIF from memory. Never throws; a damaged file gives ok=false plus
// whatever records were readable.
QsoParse parseQsoLog(const QByteArray& data);

// The header PiDroid writes at the top of a new log.
QByteArray qsoFreshHeader();

struct QsoRepairReport
{
    bool    repaired = false;       // a damaged file was set aside and replaced
    bool    failed = false;         // damaged, and could not be set aside: the file is left alone
    int     recovered = 0;          // records carried into the new file
    int     skipped = 0;            // records that could not be carried over
    QString setAsidePath;           // where the damaged file now is
    QString problem;                // what was wrong
};

// Check the file at 'path'; if it is damaged, set it aside and heal it. A file
// that is missing or empty is fine. Cheap enough to call before every write.
QsoRepairReport qsoCheckAndRepair(const QString& path);

// Check and repair, then read. A missing file gives an empty log. Returns
// false only if the file exists and cannot be read.
bool qsoLoad(const QString& path, QsoParse* out, QsoRepairReport* report = nullptr);

// Write the whole log (temporary file, then rename). 'header' empty = fresh.
bool qsoWriteAll(const QString& path, const QByteArray& header, const QList<QsoRecord>& records);

// Append one record (check and repair first; writes the header into a new file).
bool qsoAppend(const QString& path, const QsoRecord& record, QsoRepairReport* report = nullptr);

// Clear the log: the old file becomes <path>.bak (an older .bak is replaced)
// and a new empty log is written. 'backupPath' (optional) gets the .bak name,
// or "" if there was nothing to back up.
bool qsoClear(const QString& path, QString* backupPath = nullptr);

// ---------------------------------------------------------------------------
// Making and asking
// ---------------------------------------------------------------------------
struct QsoNew
{
    QString   myCall;
    QString   call;
    QString   name;
    QString   dest;         // talkgroup or destination as shown in Last Heard
    QString   reflector;    // reflector, or master and talkgroup
    QString   dmrId;
    QString   notes;        // becomes COMMENT; "" gives a standard comment
    QDateTime startUtc;
    QDateTime endUtc;
    bool      dmr = false;  // SUBMODE DMR, else C4FM
    bool      confirmed = true;
};

QsoRecord qsoMakeRecord(const QsoNew& n);

// "CALL|yyyyMMdd" (UTC date), upper case.
QString qsoKey(const QString& callOrId, const QDate& utcDate);

// Keys (call and DMR ID) of confirmed records, for "already logged today".
QSet<QString> qsoConfirmedKeys(const QList<QsoRecord>& recs);

// Calls and DMR IDs (upper case) of confirmed records, for the "worked before" badge.
QSet<QString> qsoWorkedSet(const QList<QsoRecord>& recs);

// Records for a station (matched on call or DMR ID), newest first.
QList<QsoRecord> qsoHistory(const QList<QsoRecord>& recs, const QString& call, const QString& dmrId);

// ---------------------------------------------------------------------------
// When to ask "Log QSO?"
// ---------------------------------------------------------------------------
constexpr qint64 kQsoPromptWindowMs = 10 * 60 * 1000;   // after you last transmitted

struct QsoPromptInput
{
    bool    callValid = false;      // a callsign is known (not just a DMR ID)
    bool    own = false;            // your own station
    bool    parrot = false;         // the Parrot
    bool    loggingOff = false;     // replay, or PIDROID_QSO_LOG=0
    qint64  msSinceTx = -1;         // since you last transmitted; < 0 = not this run
    qint64  windowMs = kQsoPromptWindowMs;
    bool    loggedToday = false;    // already a confirmed record for this station today
    bool    declinedToday = false;  // you said No today, or were already asked today (once per call per day)
};

// The prompt only decides WHEN to ask. It never decides what is a contact.
bool qsoShouldPrompt(const QsoPromptInput& in);

} // namespace PiDroid
