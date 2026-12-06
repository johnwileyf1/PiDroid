// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "core/QsoLogStore.h"
#include "app/Version.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <algorithm>

namespace PiDroid {

// ---------------------------------------------------------------------------
// ASCII
// ---------------------------------------------------------------------------
QString qsoAscii(const QString& in)
{
    QString out;
    out.reserve(in.size());
    const QString nfd = in.normalized(QString::NormalizationForm_D);
    for (const QChar ch : nfd) {
        const ushort u = ch.unicode();
        if (u == '\n' || u == '\r' || u == '\t') { out += QLatin1Char(' '); continue; }
        if (u < 0x20 || u == 0x7F) { out += QLatin1Char(' '); continue; }
        if (u < 0x7F) { out += ch; continue; }
        switch (u) {
        case 0x00B7: case 0x2022: case 0x2013: case 0x2014: case 0x2212:   // dot, bullet, dashes, minus
            out += QLatin1Char('-'); break;
        case 0x2018: case 0x2019: out += QLatin1Char('\''); break;
        case 0x201C: case 0x201D: out += QLatin1Char('"'); break;
        case 0x00DF: out += QLatin1String("ss"); break;
        case 0x00E6: out += QLatin1String("ae"); break;
        case 0x00C6: out += QLatin1String("AE"); break;
        case 0x00F8: out += QLatin1Char('o'); break;
        case 0x00D8: out += QLatin1Char('O'); break;
        case 0x0142: out += QLatin1Char('l'); break;
        case 0x0141: out += QLatin1Char('L'); break;
        case 0x0111: out += QLatin1Char('d'); break;
        case 0x0110: out += QLatin1Char('D'); break;
        case 0x00A0: out += QLatin1Char(' '); break;
        default:
            // Combining marks (accents) split off by the normalisation vanish.
            if (ch.category() == QChar::Mark_NonSpacing) break;
            out += QLatin1Char('?');
        }
    }
    return out.simplified();
}

// ---------------------------------------------------------------------------
// QsoRecord
// ---------------------------------------------------------------------------
namespace {
QByteArray upperName(const char* n) { return QByteArray(n).toUpper(); }
}

QString QsoRecord::get(const char* name) const
{
    const QByteArray n = upperName(name);
    for (const auto& f : fields_)
        if (f.first == n) return QString::fromUtf8(f.second);
    return QString();
}

bool QsoRecord::has(const char* name) const
{
    const QByteArray n = upperName(name);
    for (const auto& f : fields_)
        if (f.first == n) return true;
    return false;
}

void QsoRecord::set(const char* name, const QString& value)
{
    const QByteArray n = upperName(name);
    const QByteArray v = qsoAscii(value).toLatin1();
    raw_.clear();
    for (int i = 0; i < fields_.size(); ++i) {
        if (fields_[i].first != n) continue;
        if (v.isEmpty()) fields_.removeAt(i);
        else             fields_[i].second = v;
        return;
    }
    if (!v.isEmpty()) fields_.append(qMakePair(n, v));
}

void QsoRecord::addFieldAsRead(const QByteArray& upperNameBytes, const QByteArray& value)
{
    fields_.append(qMakePair(upperNameBytes, value));
}

QDateTime QsoRecord::startUtc() const
{
    QDateTime d = QDateTime::fromString(get("QSO_DATE") + get("TIME_ON"), QStringLiteral("yyyyMMddHHmmss"));
    if (d.isValid()) d.setTimeSpec(Qt::UTC);
    return d;
}

QDateTime QsoRecord::endUtc() const
{
    QDateTime d = QDateTime::fromString(get("QSO_DATE_OFF") + get("TIME_OFF"), QStringLiteral("yyyyMMddHHmmss"));
    if (d.isValid()) d.setTimeSpec(Qt::UTC);
    return d;
}

QByteArray QsoRecord::toAdif() const
{
    if (!raw_.isEmpty()) return raw_;
    QByteArray r;
    for (const auto& f : fields_)
        r += "<" + f.first + ":" + QByteArray::number(f.second.size()) + ">" + f.second + " ";
    r += "<EOR>";
    return r;
}

// ---------------------------------------------------------------------------
// Header
// ---------------------------------------------------------------------------
QByteArray qsoFreshHeader()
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

// ---------------------------------------------------------------------------
// Reader
// ---------------------------------------------------------------------------
namespace {

inline bool isWs(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

int skipWs(const QByteArray& d, int pos)
{
    while (pos < d.size() && isWs(d[pos])) ++pos;
    return pos;
}

bool validName(const QByteArray& n)
{
    if (n.isEmpty() || n.size() > 40) return false;
    for (char c : n)
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}

// Text values may hold tab, line feed and carriage return but no other control byte.
bool hasBadControl(const QByteArray& v)
{
    for (char c : v) {
        const uchar u = uchar(c);
        if (u == 0 || (u < 0x20 && u != '\t' && u != '\n' && u != '\r')) return true;
    }
    return false;
}

} // namespace

QsoParse parseQsoLog(const QByteArray& d)
{
    QsoParse out;
    const int n = d.size();
    if (n == 0) return out;

    const QByteArray lower = d.toLower();

    auto fail = [&out](const QString& why) {
        out.ok = false;
        if (out.problem.isEmpty()) out.problem = why;
    };

    if (d.contains('\0')) fail(QStringLiteral("the file contains binary data"));

    // Header: free text up to <EOH>. A file with no header is fine if it
    // starts with a field; text with no <EOH> means the header is broken.
    int pos = 0;
    const int eoh = lower.indexOf("<eoh>");
    if (eoh >= 0) {
        pos = eoh + 5;
        if (pos < n && d[pos] == '\r') ++pos;
        if (pos < n && d[pos] == '\n') ++pos;
        out.header = d.left(pos);
    } else {
        const int p = skipWs(d, 0);
        if (p < n && d[p] != '<')
            fail(QStringLiteral("the file has no end-of-header marker"));
    }

    // Records.
    QsoRecord cur;
    int curFields = 0;
    bool open = false;

    // On a bad record: note it, drop what was read of it, and carry on after
    // the next <EOR> at or beyond the current position.
    auto resync = [&](const QString& why) {
        fail(why);
        ++out.badRecords;
        const int e = lower.indexOf("<eor>", pos);
        pos = (e < 0) ? n : e + 5;
        cur = QsoRecord();
        curFields = 0;
        open = false;
    };

    int recStart = pos;
    while (true) {
        pos = skipWs(d, pos);
        if (pos >= n) break;
        if (!open) recStart = pos;

        if (d[pos] != '<') {
            if (!open) {                          // stray text between records: skip it, keep the next record
                fail(QStringLiteral("unreadable text between records"));
                const int nx = d.indexOf('<', pos);
                pos = (nx < 0) ? n : nx;
                continue;
            }
            resync(QStringLiteral("unreadable text inside a record"));
            continue;
        }
        const int gt = d.indexOf('>', pos);
        if (gt < 0 || gt - pos > 80) {
            resync(QStringLiteral("a field tag is cut off"));
            continue;
        }
        const QList<QByteArray> parts = d.mid(pos + 1, gt - pos - 1).split(':');
        const QByteArray name = parts.value(0).trimmed().toUpper();
        if (!validName(name)) {
            resync(QStringLiteral("a field tag is garbled"));
            continue;
        }
        open = true;

        if (name == "EOR") {
            pos = gt + 1;
            if (curFields > 0) {
                cur.setRaw(d.mid(recStart, pos - recStart).trimmed());
                out.records.append(cur);
            }
            cur = QsoRecord();
            curFields = 0;
            open = false;
            continue;
        }
        if (name == "EOH") {
            resync(QStringLiteral("a second end-of-header marker inside the records"));
            continue;
        }
        if (parts.size() < 2) {
            resync(QStringLiteral("a field has no length"));
            continue;
        }
        bool okLen = false;
        const int len = parts[1].trimmed().toInt(&okLen);
        if (!okLen || len < 0) {
            resync(QStringLiteral("a field has a bad length"));
            continue;
        }
        const int vstart = gt + 1;
        if (vstart + len > n) {
            resync(QStringLiteral("the last record is cut off"));
            continue;
        }
        const QByteArray value = d.mid(vstart, len);
        if (hasBadControl(value)) {
            resync(QStringLiteral("a field holds binary data"));
            continue;
        }
        const int next = vstart + len;
        if (next < n && d[next] != '<' && !isWs(d[next])) {
            resync(QStringLiteral("a field is longer or shorter than its length says"));
            continue;
        }
        cur.addFieldAsRead(name, value);
        ++curFields;
        pos = next;
    }

    if (open) {                       // fields read, but the record never ended
        fail(QStringLiteral("the last record has no end marker"));
        ++out.badRecords;
    }
    return out;
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------
namespace {

bool readAll(const QString& path, QByteArray* data)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    *data = f.readAll();
    return true;
}

QByteArray endWithNewline(QByteArray h)
{
    if (!h.isEmpty() && !h.endsWith('\n')) h += '\n';
    return h;
}

} // namespace

bool qsoWriteAll(const QString& path, const QByteArray& header, const QList<QsoRecord>& records)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.write(header.isEmpty() ? qsoFreshHeader() : endWithNewline(header));
    for (const QsoRecord& r : records) {
        out.write(r.toAdif());
        out.write("\n");
    }
    return out.commit();
}

QsoRepairReport qsoCheckAndRepair(const QString& path)
{
    QsoRepairReport rep;
    if (!QFile::exists(path)) return rep;
    QByteArray data;
    if (!readAll(path, &data)) return rep;          // unreadable is not "damaged"
    if (data.isEmpty()) return rep;

    const QsoParse p = parseQsoLog(data);
    if (p.ok) return rep;

    rep.problem = p.problem;

    // 1. Set the damaged file aside. Never overwrite an earlier set-aside file.
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    QString aside = path + QStringLiteral(".damaged_") + stamp;
    for (int i = 2; QFile::exists(aside) && i < 100; ++i)
        aside = path + QStringLiteral(".damaged_") + stamp + QStringLiteral("_") + QString::number(i);
    if (QFile::exists(aside) || !QFile::rename(path, aside)) {
        rep.failed = true;                          // leave the file exactly as it is
        return rep;
    }
    rep.setAsidePath = aside;

    // 2. Heal: a new log from the records that were read in full and have a callsign.
    QList<QsoRecord> good;
    for (const QsoRecord& r : p.records)
        if (!r.call().isEmpty()) good.append(r);
    rep.recovered = good.size();
    rep.skipped = p.badRecords + (p.records.size() - good.size());

    if (!qsoWriteAll(path, p.header.isEmpty() ? QByteArray() : p.header, good)) {
        rep.failed = true;                          // the set-aside copy is safe; no new file yet
        return rep;
    }
    rep.repaired = true;
    return rep;
}

bool qsoLoad(const QString& path, QsoParse* out, QsoRepairReport* report)
{
    const QsoRepairReport rep = qsoCheckAndRepair(path);
    if (report) *report = rep;
    *out = QsoParse();
    if (!QFile::exists(path)) {
        out->header = qsoFreshHeader();
        return true;
    }
    QByteArray data;
    if (!readAll(path, &data)) return false;
    *out = parseQsoLog(data);
    if (out->header.isEmpty()) out->header = qsoFreshHeader();
    return true;
}

bool qsoAppend(const QString& path, const QsoRecord& record, QsoRepairReport* report)
{
    const QsoRepairReport rep = qsoCheckAndRepair(path);
    if (report) *report = rep;
    if (rep.failed) return false;

    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    const bool isNew = !f.exists() || f.size() == 0;
    if (!f.open(QIODevice::Append)) return false;
    if (isNew) f.write(qsoFreshHeader());
    f.write(record.toAdif());
    f.write("\n");
    f.flush();
    return true;
}

bool qsoClear(const QString& path, QString* backupPath)
{
    if (backupPath) backupPath->clear();
    bool hasRecords = false;
    if (QFile::exists(path) && QFileInfo(path).size() > 0) {
        QByteArray data;
        hasRecords = !readAll(path, &data) || !parseQsoLog(data).records.isEmpty()
                     || !parseQsoLog(data).ok;     // unreadable or damaged: keep a copy
    }
    if (hasRecords) {
        const QString bak = path + QStringLiteral(".bak");
        QFile::remove(bak);                         // only the previous .bak
        if (!QFile::rename(path, bak)) return false;
        if (backupPath) *backupPath = bak;
    }
    return qsoWriteAll(path, QByteArray(), QList<QsoRecord>());
}

// ---------------------------------------------------------------------------
// Making and asking
// ---------------------------------------------------------------------------
QsoRecord qsoMakeRecord(const QsoNew& n)
{
    QsoRecord r;
    const QString refl = n.reflector.trimmed();
    r.set("CALL", n.call.trimmed().toUpper());
    r.set("NAME", n.name);
    r.set("QSO_DATE", n.startUtc.toUTC().toString(QStringLiteral("yyyyMMdd")));
    r.set("TIME_ON", n.startUtc.toUTC().toString(QStringLiteral("HHmmss")));
    r.set("QSO_DATE_OFF", n.endUtc.toUTC().toString(QStringLiteral("yyyyMMdd")));
    r.set("TIME_OFF", n.endUtc.toUTC().toString(QStringLiteral("HHmmss")));
    r.set("MODE", QStringLiteral("DIGITALVOICE"));
    r.set("SUBMODE", n.dmr ? QStringLiteral("DMR") : QStringLiteral("C4FM"));
    r.set("PROP_MODE", QStringLiteral("INTERNET"));
    r.set("STATION_CALLSIGN", n.myCall.trimmed().toUpper());
    r.set("OPERATOR", n.myCall.trimmed().toUpper());
    QString comment = n.notes.trimmed();
    if (comment.isEmpty())
        comment = refl.isEmpty() ? QStringLiteral("PiDroid: logged by the operator.")
            : n.dmr ? QStringLiteral("PiDroid: logged by the operator on %1.").arg(refl)
                    : QStringLiteral("PiDroid: logged by the operator on YSF reflector %1.").arg(refl);
    r.set("COMMENT", comment);
    r.set("APP_PIDROID_REFLECTOR", refl);
    r.set("APP_PIDROID_DMRID", n.dmrId);
    r.set("APP_PIDROID_TO", n.dest);
    if (n.confirmed) r.set("APP_PIDROID_CONFIRMED", QStringLiteral("Y"));
    return r;
}

QString qsoKey(const QString& callOrId, const QDate& utcDate)
{
    return callOrId.trimmed().toUpper() + QLatin1Char('|') + utcDate.toString(QStringLiteral("yyyyMMdd"));
}

QSet<QString> qsoConfirmedKeys(const QList<QsoRecord>& recs)
{
    QSet<QString> keys;
    for (const QsoRecord& r : recs) {
        if (!r.confirmed()) continue;
        const QDateTime on = r.startUtc();
        if (!on.isValid()) continue;
        const QDate d = on.date();
        if (!r.call().isEmpty())  keys.insert(qsoKey(r.call(), d));
        if (!r.dmrId().isEmpty()) keys.insert(qsoKey(r.dmrId(), d));
    }
    return keys;
}

QSet<QString> qsoWorkedSet(const QList<QsoRecord>& recs)
{
    QSet<QString> s;
    for (const QsoRecord& r : recs) {
        if (!r.confirmed()) continue;
        if (!r.call().isEmpty())  s.insert(r.call());
        if (!r.dmrId().isEmpty()) s.insert(r.dmrId().toUpper());
    }
    return s;
}

QList<QsoRecord> qsoHistory(const QList<QsoRecord>& recs, const QString& call, const QString& dmrId)
{
    const QString c = call.trimmed().toUpper();
    const QString id = dmrId.trimmed();
    QList<QsoRecord> out;
    for (int i = recs.size() - 1; i >= 0; --i) {
        const QsoRecord& r = recs[i];
        if ((!c.isEmpty() && r.call() == c) || (!id.isEmpty() && r.dmrId() == id))
            out.append(r);
    }
    std::stable_sort(out.begin(), out.end(), [](const QsoRecord& a, const QsoRecord& b) {
        return a.startUtc() > b.startUtc();
    });
    return out;
}

bool qsoShouldPrompt(const QsoPromptInput& in)
{
    if (in.loggingOff || !in.callValid || in.own || in.parrot) return false;
    if (in.msSinceTx < 0 || in.msSinceTx > in.windowMs) return false;
    if (in.loggedToday || in.declinedToday) return false;
    return true;
}

} // namespace PiDroid
