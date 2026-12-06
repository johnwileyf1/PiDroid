// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

#include "core/QsoLogStore.h"
#include <QSet>
#include <QDateTime>
#include <QPoint>
class QFrame;
class QLabel;
class QPushButton;

#include <QMainWindow>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QDateTime>

class QLabel;
class QPushButton;
class QComboBox;
class QToolButton;

namespace Ui {
class MainWindow;
}

namespace PiDroid
{

class PipelineController;
class DialMeter;
class StatusLight;
class LastHeardWidget;
class DmrDirectory;
class YsfReflectorList;
class DmrTalkgroups;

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
    void openSettings(bool firstRun);
    void onReflectorChosen(int index);
    void onHelpClicked();
    void startupSequence();
    void onQsoLogClicked();
    void onRxStreamStarted(const QString& src);
    void onRxStreamEnded();
    void onTalkerAlias(const QString& text);
    void onTalkgroupChosen();
    void onDmrUserFound(quint32 id, const QString& callsign,
                        const QString& name, const QString& place);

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
    DmrDirectory*       dmrDir_ = nullptr;      // RadioID.net callsign lookup
    QTimer*             connectTimer_ = nullptr;
    bool                registered_ = false;
    bool                txActive_ = false;      // our own transmission is on
    QLabel*             lblAudioNotice_ = nullptr;
    QStringList         audioNotices_;
    bool                audioNoticeError_ = false;
    void clearAudioNotices();

    // Mode (YSF / DMR). The window switches modes in place, no restart:
    // buildModeUi() creates the mode widgets once; applyModeUi() shows the
    // current mode in them; requestMode() is what the mode buttons call.
    bool                dmr_ = false;
    QLabel*             lblModeBadge_ = nullptr;    // DMR / YSF, beside the logo
    QPushButton*        btnModeYsf_ = nullptr;      // mode buttons, bottom row
    QPushButton*        btnModeDmr_ = nullptr;
    QPushButton*        btnModeDstar_ = nullptr;    // greyed out: not available yet
    QLabel*             lblMaster_ = nullptr;       // replaces the reflector box in DMR mode
    QLabel*             lblTalkgroup_ = nullptr;    // "TG" caption, DMR mode only
    QToolButton*        btnTgUpdate_ = nullptr;     // "update the talkgroup list now", DMR mode only
    DmrTalkgroups*      tgList_ = nullptr;          // BrandMeister talkgroup names
    QComboBox*          cmbTalkgroup_ = nullptr;    // talkgroup picker / entry, DMR mode only
    void buildModeUi();
    void applyModeUi();
    void updateModeButtons();
    void requestMode(bool toDmr);
    void switchMode(bool toDmr);
    void updateMasterLabel();
    QString masterSummary() const;
    QString masterName() const;
    void showTalkgroup();
    void populateTalkgroupCombo();

    // Reflector picker / link state (F1)
    YsfReflectorList*   reflectors_ = nullptr;
    bool                linked_ = false;
    bool                spacePtt_ = false;   // PTT currently held by the space bar

    // QSO log (F5): the station currently being heard
    QDateTime           rxStart_;
    QString             rxCall_;
    QString             rxDest_;
    QString             rxAlias_;           // DMR talker alias of that station
    QString             pendingAlias_;      // alias that arrived before its header
    QDateTime           pendingAliasAt_;
    QString             linkedReflector_;
    void flushRxQso();

    // QSO log (F5): the operator decides what is a contact. After you have
    // transmitted, a heard station not yet logged today gets a non-modal
    // "Log QSO with <call>?" strip. Never a dialog: the space bar keys PTT.
    QFrame*             qsoStrip_ = nullptr;
    QLabel*             qsoStripText_ = nullptr;
    QPushButton*        btnQsoYes_ = nullptr;
    QPushButton*        btnQsoNo_ = nullptr;
    QPushButton*        btnQsoDismiss_ = nullptr;
    bool                qsoPending_ = false;
    QsoNew              qsoPendingRec_;
    QTimer*             qsoPulse_ = nullptr;        // pulses the strip border for a few seconds
    int                 qsoPulseCount_ = 0;
    void setQsoStripLook(bool bright);
    QDateTime           lastTxEnd_;                 // when you last stopped transmitting
    QSet<QString>       qsoDeclined_;               // "CALL|yyyyMMdd" you said No to
    QSet<QString>       qsoAsked_;                  // "CALL|yyyyMMdd" already asked (answered or not): ask once per day
    QSet<QString>       qsoLoggedKeys_;             // confirmed, from the log
    void buildQsoStrip();
    void refreshQsoCache();
    void showQsoPrompt(const QsoNew& n);
    void showQsoNotice(const QString& text);
    void hideQsoStrip();
    void onQsoYes();
    void onQsoNo();
    void checkQsoLogAtStart();
    bool logQso(const QsoNew& n);
    bool loggingOff() const;
    void onLastHeardClicked(const QString& shown, const QString& rawId, const QString& dest,
                            const QDateTime& startUtc, const QDateTime& endUtc,
                            bool isTx, const QPoint& globalPos);
    QsoNew makeQsoFor(const QString& call, const QString& dmrId, const QString& dest,
                      const QDateTime& startUtc, const QDateTime& endUtc) const;
    void populateReflectorCombo();
    void syncReflectorSelection();
    void updateLinkControls();
};

} // namespace PiDroid
