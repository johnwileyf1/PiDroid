// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

#include <QDialog>
#include <QStringList>

namespace Ui { class SettingsDialog; }

namespace PiDroid {

class YsfReflectorList;

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = nullptr);
    ~SettingsDialog();

    // First run of a new install: show a short welcome line above the tabs.
    void setFirstRun(bool firstRun);

private slots:
    void onAccepted();
    void onAdvancedInputClicked();
    void onAdvancedOutputClicked();
    void onReflectorChosen(int index);

private:
    void startDeviceEnumeration();
    void applyDeviceLists(const QStringList& inputs,
                          const QStringList& outputs,
                          qint64 elapsedMs);
    void loadFromConfig();
    void populateReflectorCombo();

    static QString friendlyDeviceName(const QString& rawName);
    static bool isUsableDevice(const QString& rawName);

    Ui::SettingsDialog* ui;
    YsfReflectorList*   reflectors_ = nullptr;
    QStringList         allInputNames_;    // unfiltered, for the Advanced picker
    QStringList         allOutputNames_;
};

} // namespace PiDroid
