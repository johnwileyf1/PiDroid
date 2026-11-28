// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

// include/gui/QsoLogDialog.h
//
// ADIF QSO log (F5): writer used by MainWindow plus a small review dialog.
// File: ~/.local/share/pidroid/qso.adi

#include <QDialog>
#include <QDateTime>
#include <QString>

class QTableWidget;
class QLabel;

namespace PiDroid {

QString qsoLogPath();

// Append one ADIF record for a station heard on the reflector. Creates the
// file (with an ADIF header) if needed. Never throws; a file error is logged
// once and ignored so audio is never affected.
void appendQsoRecord(const QString& myCall,
                     const QString& heardCall,
                     const QString& dest,
                     const QString& reflector,
                     const QDateTime& startUtc,
                     const QDateTime& endUtc);

class QsoLogDialog : public QDialog
{
    Q_OBJECT

public:
    explicit QsoLogDialog(QWidget* parent = nullptr);

private slots:
    void reload();
    void removeSelected();
    void showFolder();

private:
    QTableWidget* table_   = nullptr;
    QLabel*       summary_ = nullptr;
};

} // namespace PiDroid
