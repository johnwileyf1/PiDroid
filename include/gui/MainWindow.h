// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

#include <QMainWindow>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QDateTime>

class QLabel;

namespace Ui {
class MainWindow;
}

namespace PiDroid
{

class PipelineController;
class DialMeter;
class StatusLight;
class LastHeardWidget;
class YsfReflectorList;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow();

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private slots:
    void onConnectClicked();
    void onDisconnectClicked();

    void onPttPressed();
    void onPttReleased();

    void onSettingsClicked();
    void onReflectorChosen(int index);
    void onHelpClicked();
    void onQsoLogClicked();
    void onRxStreamStarted(const QString& src);
    void onRxStreamEnded();

    void onStatusMessage(const QString& msg);
    void onTxStateChanged(bool active);
    void onRxStateChanged(bool active);

    void onCallInfoUpdated(const QString& src,
                           const QString& dst,
                           uint8_t        callMode);
    void onConnectionInfo(const QString& host,
                          quint16        port,
                          quint16        localPort);
    void onConnectionHealthChanged(bool registered, int staleSeconds);
    void onAudioLevelUpdated(float rawRmsDbfs, float alcGain);
    void onRxLevelUpdated(float rmsDbfs);
    void onHardwareStatusChanged(bool connected);
    void onAudioNotice(const QString& text, bool isError);

private:
    Ui::MainWindow* ui;
    PipelineController* pipeline_;
    DialMeter*         levelMeter_ = nullptr;
    StatusLight*        connLight_ = nullptr;
    StatusLight*        hwLight_ = nullptr;
    LastHeardWidget*    lastHeard_ = nullptr;
    QTimer*             connectTimer_ = nullptr;
    bool                registered_ = false;
    QLabel*             lblAudioNotice_ = nullptr;
    QStringList         audioNotices_;
    bool                audioNoticeError_ = false;
    void clearAudioNotices();

    // Reflector picker / link state (F1)
    YsfReflectorList*   reflectors_ = nullptr;
    bool                linked_ = false;
    bool                spacePtt_ = false;   // PTT currently held by the space bar

    // QSO log (F5): the station currently being heard
    QDateTime           rxStart_;
    QString             rxCall_;
    QString             rxDest_;
    QString             linkedReflector_;
    void flushRxQso();
    void populateReflectorCombo();
    void syncReflectorSelection();
    void updateLinkControls();
};

} // namespace PiDroid
