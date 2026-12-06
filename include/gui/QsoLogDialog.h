// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

// include/gui/QsoLogDialog.h
//
// ADIF QSO log (F5): the review and edit dialog. The file itself is handled by
// core/QsoLogStore.h. Only contacts the operator confirmed are logged.
// File: ~/.local/share/pidroid/qso.adi

#include <QDialog>
#include <QString>

class QTableWidget;
class QLabel;

namespace PiDroid {

QString qsoLogPath();

class QsoLogDialog : public QDialog
{
    Q_OBJECT

public:
    explicit QsoLogDialog(QWidget* parent = nullptr);

private slots:
    void reload();
    void newRecord();
    void editSelected();
    void removeSelected();
    void clearAll();
    void showFolder();

private:
    QTableWidget* table_   = nullptr;
    QLabel*       summary_ = nullptr;
    QLabel*       notice_  = nullptr;
};

} // namespace PiDroid
