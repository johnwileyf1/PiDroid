// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "app/Version.h"
#include "gui/MainWindow.h"
#include "gui/ScreenFit.h"
#include "ui_MainWindow.h"
#include "core/PipelineController.h"
#include "core/DmrDirectory.h"
#include "core/DmrTalkgroups.h"
#include "app/AppConfig.h"
#include "gui/SettingsDialog.h"
#include "gui/DialMeter.h"
#include "gui/StatusLight.h"
#include "gui/LastHeardWidget.h"
#include "gui/QsoLogDialog.h"
#include "core/QsoLogStore.h"
#include "core/TxSession.h"
#include "gui/LogoBadge.h"
#include "gui/DashboardTheme.h"
#include "ysf/YSFDefines.h"
#include "ysf/YsfReflectorList.h"
#include "utils/LogMacros.h"

#include <QTimer>
#include <QString>
#include <QLabel>
#include <QComboBox>
#include <QSignalBlocker>
#include <QCheckBox>
#include <QApplication>
#include <QKeyEvent>
#include <QTextEdit>
#include <QMessageBox>
#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QProcess>
#include <QTextBrowser>
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>
#include <QStringList>
#include <QUrl>
#include <QCompleter>
#include <QToolButton>
#include <QSet>
#include <QLineEdit>
#include <QFont>
#include <QFrame>
#include <QMenu>
#include <QAction>
#include <QDesktopServices>
#include <QTableWidget>
#include <QHeaderView>

namespace PiDroid {

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent), ui(new Ui::MainWindow), pipeline_(new PipelineController(this))
{
    ui->setupUi(this);
    setWindowTitle(QStringLiteral("PiDroid v") + QStringLiteral(PIDROID_VERSION));

    // Dashboard level meter lives in the right-hand column.
    levelMeter_ = new DialMeter(this);
    ui->meterLayout->addWidget(levelMeter_);

    ui->logoLayout->addWidget(new LogoBadge(this));
    connLight_ = new StatusLight(this);
    hwLight_   = new StatusLight(this);
    connLight_->setText(tr("Disconnected"));
    hwLight_->setText(tr("Vocoder: --"));
    ui->lightLayout->addWidget(connLight_);
    ui->lightLayout->addWidget(hwLight_);
    lastHeard_ = new LastHeardWidget(this);
    ui->lastHeardLayout->addWidget(lastHeard_);
    lblAudioNotice_ = new QLabel(this);
    lblAudioNotice_->setWordWrap(true);
    lblAudioNotice_->setVisible(false);
    ui->footerLayout->insertWidget(4, lblAudioNotice_, 1);
    buildQsoStrip();
    connect(lastHeard_, &LastHeardWidget::callsignClicked, this, &MainWindow::onLastHeardClicked);
    QTimer::singleShot(0, this, &MainWindow::checkQsoLogAtStart);
    setWindowIcon(LogoBadge::makeIcon(128));
    setStyleSheet(Theme::styleSheet());

    connectTimer_ = new QTimer(this);
    connectTimer_->setSingleShot(true);
    connect(connectTimer_, &QTimer::timeout, this, [this] {
        if (!registered_) {
            connLight_->setState(StatusLight::State::Error);
            connLight_->setText(dmr_ ? tr("No reply from master")
                                     : tr("No reply from reflector"));
        }
    });
    connect(ui->btnToggleLog, &QPushButton::toggled, this, [this](bool on) {
        ui->txtLog->setVisible(on);
        ui->btnToggleLog->setText(on ? tr("Hide log") : tr("Show log"));
    });

    // Load configuration (no UI fields to populate anymore)
    AppConfig::instance().load();
    {
        // Fixed start-up mode, or the last used one (the chooser, if asked,
        // runs once the window is up, see startupSequence()).
        AppConfig& c0 = AppConfig::instance();
        dmr_ = AppConfig::modeForStart(c0.startMode(), c0.mode()) == Mode::Dmr;
        c0.setMode(dmr_ ? Mode::Dmr : Mode::Ysf);
    }

    // Connect signals
    connect(pipeline_, &PipelineController::statusMessage,  this, &MainWindow::onStatusMessage);
    connect(pipeline_, &PipelineController::txStateChanged, this, &MainWindow::onTxStateChanged);
    connect(pipeline_, &PipelineController::rxStateChanged, this, &MainWindow::onRxStateChanged);
    connect(pipeline_, &PipelineController::callInfoUpdated,      this, &MainWindow::onCallInfoUpdated);
    connect(pipeline_, &PipelineController::connectionInfo,       this, &MainWindow::onConnectionInfo);
    connect(pipeline_, &PipelineController::connectionHealthChanged, this, &MainWindow::onConnectionHealthChanged);
    connect(pipeline_, &PipelineController::audioLevelUpdated,    this, &MainWindow::onAudioLevelUpdated);
    connect(pipeline_, &PipelineController::rxLevelUpdated, this, &MainWindow::onRxLevelUpdated);
    connect(pipeline_, &PipelineController::hardwareStatusChanged, this, &MainWindow::onHardwareStatusChanged);
    connect(pipeline_, &PipelineController::audioNotice, this, &MainWindow::onAudioNotice);
    connect(pipeline_, &PipelineController::rxStreamStarted, this, &MainWindow::onRxStreamStarted);
    connect(pipeline_, &PipelineController::rxStreamEnded,   this, &MainWindow::onRxStreamEnded);
    connect(pipeline_, &PipelineController::talkerAlias,     this, &MainWindow::onTalkerAlias);

    dmrDir_ = new DmrDirectory(this);
    connect(dmrDir_, &DmrDirectory::userFound, this, &MainWindow::onDmrUserFound);

    connect(ui->btnConnect,    &QPushButton::clicked,   this, &MainWindow::onConnectClicked);
    connect(ui->btnDisconnect, &QPushButton::clicked,   this, &MainWindow::onDisconnectClicked);
    connect(ui->btnPtt,        &QPushButton::pressed,   this, &MainWindow::onPttPressed);
    connect(ui->btnPtt,        &QPushButton::released,  this, &MainWindow::onPttReleased);
    connect(ui->btnSettings,   &QPushButton::clicked,   this, &MainWindow::onSettingsClicked);
    connect(ui->btnHelp,       &QPushButton::clicked,   this, &MainWindow::onHelpClicked);
    connect(ui->btnQsoLog,     &QPushButton::clicked,   this, &MainWindow::onQsoLogClicked);
    connect(ui->chkMute, &QCheckBox::toggled, this,
            [this](bool on) { pipeline_->setRxMuted(on); });
    qApp->installEventFilter(this);     // space-bar PTT, see eventFilter()
    ui->btnPtt->setFocus();

    // Reflector picker: same list and cache as the Settings dialog. The
    // network refresh is deferred so it never competes with an auto-connect.
    reflectors_ = new YsfReflectorList(this);
    reflectors_->loadCache();
    populateReflectorCombo();
    connect(ui->cmbReflector, QOverload<int>::of(&QComboBox::activated),
            this, &MainWindow::onReflectorChosen);
    connect(reflectors_, &YsfReflectorList::updated,
            this, &MainWindow::populateReflectorCombo);
    connect(reflectors_, &YsfReflectorList::refreshFailed, this,
            [this](const QString&) {
        if (reflectors_->reflectors().isEmpty())
            ui->cmbReflector->lineEdit()->setPlaceholderText(
                tr("List unavailable"));
    });
    if (!dmr_ && reflectors_->cacheIsStale())
        QTimer::singleShot(3000, reflectors_, [this] { reflectors_->refresh(); });

    // Talkgroup names for the TG box: cache or built-in list now, a download
    // later if the cache is missing or a week old (DMR mode only).
    tgList_ = new DmrTalkgroups(this);
    tgList_->loadCache();
    populateTalkgroupCombo();
    connect(tgList_, &DmrTalkgroups::updated, this, [this] {
        populateTalkgroupCombo();
        updateMasterLabel();
        if (btnTgUpdate_)
            btnTgUpdate_->setToolTip(tr("Talkgroup list updated: %1 talkgroups. Click to update again.")
                                         .arg(tgList_->groups().size()));
    });
    connect(tgList_, &DmrTalkgroups::refreshFailed, this, [this](const QString&) {
        if (btnTgUpdate_)
            btnTgUpdate_->setToolTip(tr("Could not update the talkgroup list (no network?). "
                                        "The list already loaded is still in use."));
    });
    if (dmr_ && tgList_->cacheIsStale())
        QTimer::singleShot(3000, tgList_, [this] { tgList_->refresh(); });
    updateLinkControls();

    // Tooltips (patch 11)
    ui->btnConnect->setToolTip(tr("Link to the reflector shown in the box."));
    ui->btnDisconnect->setToolTip(tr("Unlink from the reflector."));
    ui->btnPtt->setToolTip(tr("Hold to talk. Holding the space bar does the same."));
    ui->btnSettings->setToolTip(tr("Your callsign, audio devices and default reflector."));
    ui->btnHelp->setToolTip(tr("About PiDroid, the Quick Start Guide and the Users Manual."));
    ui->btnQsoLog->setToolTip(tr("Your QSO log (ADIF): contacts you confirmed. Edit, add or clear records."));
    ui->btnToggleLog->setToolTip(tr("Show or hide PiDroid's message log."));
    ui->lblTx->setToolTip(tr("Whether you are transmitting."));
    ui->lblRx->setToolTip(tr("Whether a station is being received."));
    ui->lblAlcGain->setToolTip(tr("Automatic Level Control: the gain applied to your microphone while you transmit."));
    connLight_->setToolTip(tr("Link to the reflector: grey = not linked, amber = connecting, green = linked, red = no reply."));
    buildModeUi();      // badge and mode buttons
    applyModeUi();      // shows the current mode: title, master box, tooltips, PTT
    hwLight_->setToolTip(tr("DVStick30 vocoder. It must be green to transmit or hear audio."));
    levelMeter_->setToolTip(tr("Audio level: red while you transmit, green while you receive. "
                               "While you transmit it shows the level sent to the vocoder; "
                               "the amber mark is the level the ALC aims for."));
    levelMeter_->setTargetMarkDbfs(TxSession::alcTargetDbfs());

    // Start-up: ask which mode (if set to), then auto-connect if configured.
    // Deferred via singleShot so the Qt event loop is running (the window is
    // up for the chooser; the DoH resolver is not touched too early).
    QTimer::singleShot(0, this, &MainWindow::startupSequence);
}

namespace {
// The start-up chooser. Returns true if a mode was picked; Cancel or closing
// the window leaves the last used mode. "Don't ask again" is returned too.
bool askStartMode(QWidget* parent, bool lastDmr, bool& pickDmr, bool& dontAsk)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(QObject::tr("PiDroid - choose a mode"));
    QVBoxLayout* lay = new QVBoxLayout(&dlg);

    QLabel* head = new QLabel(QObject::tr("Which mode do you want to use?"), &dlg);
    QFont f = head->font();
    f.setPointSize(f.pointSize() + 2);
    f.setBold(true);
    head->setFont(f);
    lay->addWidget(head);

    QHBoxLayout* row = new QHBoxLayout;
    QPushButton* bYsf   = new QPushButton(QObject::tr("YSF"), &dlg);
    QPushButton* bDmr   = new QPushButton(QObject::tr("DMR"), &dlg);
    QPushButton* bDstar = new QPushButton(QObject::tr("D-STAR"), &dlg);
    bYsf->setToolTip(QObject::tr("System Fusion reflectors."));
    bDmr->setToolTip(QObject::tr("BrandMeister talkgroups."));
    bDstar->setEnabled(false);
    bDstar->setToolTip(QObject::tr("Not available yet."));
    for (QPushButton* b : {bYsf, bDmr, bDstar}) {
        b->setMinimumSize(110, 52);
        row->addWidget(b);
    }
    lay->addLayout(row);
    (lastDmr ? bDmr : bYsf)->setDefault(true);
    (lastDmr ? bDmr : bYsf)->setFocus();

    QCheckBox* chk = new QCheckBox(QObject::tr("Don't ask again"), &dlg);
    lay->addWidget(chk);
    QLabel* hint = new QLabel(QObject::tr(
        "You can switch modes at any time with the buttons at the bottom of "
        "the window. The \"Start in\" setting in Settings brings this question back."),
        &dlg);
    hint->setWordWrap(true);
    hint->setMaximumWidth(380);
    lay->addWidget(hint);

    bool picked = false;
    QObject::connect(bYsf, &QPushButton::clicked, &dlg, [&] { picked = true; pickDmr = false; dlg.accept(); });
    QObject::connect(bDmr, &QPushButton::clicked, &dlg, [&] { picked = true; pickDmr = true;  dlg.accept(); });
    dlg.exec();
    dontAsk = picked && chk->isChecked();
    return picked;
}
} // namespace

void MainWindow::startupSequence()
{
    AppConfig& cfg = AppConfig::instance();

    // First run of a new install: there is no callsign yet, so open Settings
    // before anything else. A new user chooses their own reflector or DMR
    // details there; PiDroid has no built-in ones.
    if (cfg.needsFirstRunSetup()) {
        LOG_INFO("MainWindow", "first run: opening Settings");
        openSettings(true);
        // Settings may have set a fixed start-up mode.
        if (cfg.startMode() != StartMode::Ask) {
            const bool wantDmr =
                AppConfig::modeForStart(cfg.startMode(), cfg.mode()) == Mode::Dmr;
            if (wantDmr != dmr_)
                switchMode(wantDmr);
        }
    }

    if (cfg.startMode() == StartMode::Ask) {
        bool pickDmr = dmr_, dontAsk = false;
        if (askStartMode(this, dmr_, pickDmr, dontAsk)) {
            if (pickDmr != dmr_)
                switchMode(pickDmr);
            if (dontAsk) {
                cfg.setStartMode(pickDmr ? StartMode::Dmr : StartMode::Ysf);
                cfg.save();
            }
        }
    }

    if (!dmr_ && cfg.enableAtStart() && !cfg.defaultHost().isEmpty()) {
        cfg.setHost(cfg.defaultHost());
        cfg.setPort(cfg.defaultPort());
        onConnectClicked();
    } else if (dmr_ && cfg.dmrConnectAtStart()
               && cfg.dmrId() != 0 && !cfg.dmrPassword().isEmpty()) {
        onConnectClicked();
    }
}

MainWindow::~MainWindow()
{
    qApp->removeEventFilter(this);
    // Stop the pipeline while the UI still exists. Stopping ends any call in
    // progress and emits signals whose slots touch ui; if the pipeline were
    // left to be destroyed after "delete ui" (as a child object) that would
    // crash when the window is closed during a received call.
    if (pipeline_) {
        pipeline_->disconnect(this);
        pipeline_->stop();
    }
    delete ui;
}

void MainWindow::onConnectClicked() {
    // Read directly from AppConfig
    QString callsign = AppConfig::instance().callsign();
    QString host     = AppConfig::instance().host();
    quint16 port     = AppConfig::instance().port();

    // PIDROID_RX_REPLAY plays a DMR recording (dmr/DmrNetwork.h). In YSF mode
    // Link would go out live, which is not what a replay run is for.
    if (!dmr_ && !qEnvironmentVariableIsEmpty("PIDROID_RX_REPLAY")) {
        QMessageBox::warning(this, tr("Replay needs DMR mode"),
            tr("This run plays a DMR recording (PIDROID_RX_REPLAY is set). "
               "Switch the mode to DMR, then Link."));
        return;
    }

    if (dmr_) {
        AppConfig& c = AppConfig::instance();
        if (c.dmrId() == 0) {
            QMessageBox::warning(this, tr("DMR ID needed"),
                tr("Enter your DMR ID in Settings (DMR tab) before connecting."));
            return;
        }
        if (c.dmrPassword().isEmpty()) {
            QMessageBox::warning(this, tr("DMR password needed"),
                tr("Enter the DMR password in Settings (DMR tab) before connecting."));
            return;
        }
    } else if (callsign.trimmed().isEmpty()) {
        QMessageBox::warning(this, tr("Callsign needed"),
            tr("Enter your callsign in Settings before connecting."));
        return;
    } else if (host.trimmed().isEmpty()) {
        QMessageBox::warning(this, tr("Reflector needed"),
            tr("Choose a reflector before linking: type part of a name or "
               "number in the reflector box, then pick one from the list."));
        return;
    }

    clearAudioNotices();
    pipeline_->start(callsign, host, port);
    registered_ = false;
    connLight_->setState(StatusLight::State::Connecting);
    connLight_->setText(tr("Connecting..."));
    connectTimer_->start(8000);
    if (dmr_) {
        linkedReflector_ = masterSummary();
    } else {
        syncReflectorSelection();   // show what is actually being linked
        const int ri = reflectors_->indexOfHostPort(host, port);
        linkedReflector_ = (ri >= 0)
            ? reflectors_->reflectors()[ri].name
            : QStringLiteral("%1:%2").arg(host).arg(port);
    }
    linked_ = true;
    updateLinkControls();
    ui->btnPtt->setFocus();     // so the space bar keys the transmitter
}

void MainWindow::onDisconnectClicked()
{
    pipeline_->stop();
    flushRxQso();
    clearAudioNotices();
    connectTimer_->stop();
    registered_ = false;
    pendingAlias_.clear();
    lastHeard_->end();
    connLight_->setState(StatusLight::State::Off);
    connLight_->setText(tr("Disconnected"));
    hwLight_->setState(StatusLight::State::Off);
    hwLight_->setText(tr("Vocoder: --"));
    ui->lblConnectionInfo->setText(tr("Connection: --"));
    ui->lblCallInfo->setText(tr("Call: --"));
    linked_ = false;
    updateLinkControls();
}

// Space bar = PTT. Hold to talk, release to stop. It calls the same handlers
// as the PTT button, so the beep and the RX hand-over are identical.
bool MainWindow::eventFilter(QObject* obj, QEvent* ev)
{
    const QEvent::Type t = ev->type();

    // Never leave the transmitter keyed if the window loses focus mid-hold.
    if (obj == this && t == QEvent::WindowDeactivate && spacePtt_) {
        spacePtt_ = false;
        ui->btnPtt->setDown(false);
        onPttReleased();
        return false;
    }

    if (t != QEvent::KeyPress && t != QEvent::KeyRelease)
        return QMainWindow::eventFilter(obj, ev);

    auto* ke = static_cast<QKeyEvent*>(ev);
    if (ke->key() != Qt::Key_Space)
        return QMainWindow::eventFilter(obj, ev);

    if (t == QEvent::KeyRelease) {
        if (!spacePtt_)
            return QMainWindow::eventFilter(obj, ev);
        if (ke->isAutoRepeat())
            return true;                    // key-repeat noise, still held
        spacePtt_ = false;
        ui->btnPtt->setDown(false);
        onPttReleased();
        return true;
    }

    // Key press.
    if (spacePtt_)
        return true;                        // auto-repeat while held
    if (QApplication::activeWindow() != this
        || QApplication::activeModalWidget()
        || QApplication::activePopupWidget())
        return QMainWindow::eventFilter(obj, ev);
    QWidget* fw = QApplication::focusWidget();
    if (qobject_cast<QLineEdit*>(fw) || qobject_cast<QTextEdit*>(fw))
        return QMainWindow::eventFilter(obj, ev);   // typing a space
    if (ui->btnPtt->isDown())
        return true;                        // the mouse already holds PTT

    spacePtt_ = true;
    ui->btnPtt->setDown(true);
    onPttPressed();
    return true;
}

void MainWindow::onPttPressed()        { pipeline_->startTxPtt(); }

void MainWindow::onPttReleased()       { pipeline_->stopTxPtt(); }

void MainWindow::onSettingsClicked() {
    openSettings(false);
}

void MainWindow::openSettings(bool firstRun) {
    SettingsDialog dlg(this);
    dlg.setFirstRun(firstRun);
    dlg.exec();                         // OK saves, Cancel does not
    if (!linked_) {
        if (dmr_) updateMasterLabel();      // Settings may have changed the master or talkgroup
        else      syncReflectorSelection(); // Settings may have changed the host
    }
}

// Called when an RX stream ends (or on unlink). Runs on the GUI thread, never
// in the audio path. It only decides whether to ASK "Log QSO?"; nothing is logged here.
void MainWindow::flushRxQso()
{
    const QDateTime end = QDateTime::currentDateTimeUtc();
    const QString me = AppConfig::instance().callsign().trimmed().toUpper();
    QString heard = rxCall_.trimmed().toUpper();
    QString dmrId;
    QString heardName;
    if (dmr_) {
        // DMR: rxCall_ is the DMR ID; it goes in its own field. The callsign
        // is the talker alias's if there was one, else the RadioID.net answer
        // if one is held. ID 0 (joined mid-call, no header seen) is not logged.
        dmrId = heard;
        const QString ac = LastHeardWidget::aliasCallsign(rxAlias_);
        DmrUser du;
        if (!ac.isEmpty())
            heard = ac;
        else if (dmrId == QLatin1String("0"))
            heard.clear();
        else if (dmrDir_->cached(dmrId.toUInt(), &du))
            heard = du.callsign;
        if (dmrDir_->cached(dmrId.toUInt(), &du) && du.callsign == heard)
            heardName = du.name;
    }
    // Our own DMR ID coming back (before its callsign is known) is our echo too.
    const bool ownId = dmr_ && dmrId == QString::number(AppConfig::instance().dmrId());
    const bool parrot = dmr_ && (rxDest_.contains(QLatin1String("9990"))
                                 || rxDest_.contains(QLatin1String("Parrot"), Qt::CaseInsensitive));

    // Nothing is logged here any more. A station heard after you transmitted
    // only gets a "Log QSO?" question, and you decide.
    if (rxStart_.isValid() && rxStart_.msecsTo(end) >= 500
        && !heard.isEmpty() && !LastHeardWidget::baseCall(heard).isEmpty()) {
        const QDateTime day = rxStart_;
        QsoPromptInput in;
        in.callValid = true;
        in.own = (heard == me) || ownId;
        in.parrot = parrot;
        in.loggingOff = loggingOff();
        in.msSinceTx = txActive_ ? 0
                       : (lastTxEnd_.isValid() ? lastTxEnd_.msecsTo(end) : -1);
        in.loggedToday = qsoLoggedKeys_.contains(qsoKey(heard, day.date()))
                         || (!dmrId.isEmpty() && qsoLoggedKeys_.contains(qsoKey(dmrId, day.date())));
        // Said No, or already asked about this station today (even if the strip
        // was never answered): one question per callsign per UTC day.
        in.declinedToday = qsoDeclined_.contains(qsoKey(heard, day.date()))
                           || qsoAsked_.contains(qsoKey(heard, day.date()))
                           || (!dmrId.isEmpty() && (qsoDeclined_.contains(qsoKey(dmrId, day.date()))
                                                    || qsoAsked_.contains(qsoKey(dmrId, day.date()))));
        if (qsoShouldPrompt(in)) {
            QsoNew n = makeQsoFor(heard, dmrId, rxDest_, rxStart_, end);
            if (!heardName.isEmpty()) n.name = heardName;
            qsoAsked_.insert(qsoKey(heard, day.date()));
            if (!dmrId.isEmpty()) qsoAsked_.insert(qsoKey(dmrId, day.date()));
            showQsoPrompt(n);
        }
    }

    rxStart_ = QDateTime();
    rxCall_.clear();
    rxDest_.clear();
    rxAlias_.clear();
}

void MainWindow::onRxStreamStarted(const QString& src)
{
    const QString s = src.trimmed();
    if (rxStart_.isValid() && rxCall_ == s)
        return;                             // same stream, already open
    flushRxQso();
    rxCall_  = s;
    rxStart_ = QDateTime::currentDateTimeUtc();
}

void MainWindow::onRxStreamEnded()
{
    flushRxQso();
    // Stop the Last Heard row's timer now, not when the next call starts.
    // While we transmit, the top row is our own TX row: leave it alone.
    if (!txActive_)
        lastHeard_->end();
}

// DMR talker alias. During a call it belongs to the speaker now heard; before
// a call's header (it often arrives just ahead of it) it is held briefly and
// applied when the header comes.
void MainWindow::onTalkerAlias(const QString& text)
{
    const QString t = text.trimmed();
    if (t.isEmpty() || !dmr_) return;
    if (rxStart_.isValid()) {
        rxAlias_ = t;
        lastHeard_->setAlias(t);
    } else {
        pendingAlias_ = t;
        pendingAliasAt_ = QDateTime::currentDateTimeUtc();
    }
}

// A callsign came back from RadioID.net for a DMR ID: show it in Last Heard.
void MainWindow::onDmrUserFound(quint32 id, const QString& callsign,
                                const QString& name, const QString& place)
{
    if (!dmr_) return;
    QString details = name;
    if (!place.isEmpty())
        details += (details.isEmpty() ? QString() : QStringLiteral(", ")) + place;
    lastHeard_->setDirectoryInfo(QString::number(id), callsign, details);
}

void MainWindow::onQsoLogClicked()
{
    QsoLogDialog dlg(this);
    dlg.exec();
    refreshQsoCache();                      // you may have edited or cleared it
}

// ---------------------------------------------------------------------------
// QSO log: strip, prompt, menu
// ---------------------------------------------------------------------------
bool MainWindow::loggingOff() const
{
    const bool off = !qEnvironmentVariableIsEmpty("PIDROID_QSO_LOG")
                     && qEnvironmentVariableIntValue("PIDROID_QSO_LOG") == 0;
    return off || !qEnvironmentVariableIsEmpty("PIDROID_RX_REPLAY");
}

void MainWindow::buildQsoStrip()
{
    qsoStrip_ = new QFrame(this);
    qsoStrip_->setObjectName(QStringLiteral("qsoStrip"));
    auto* lay = new QHBoxLayout(qsoStrip_);
    lay->setContentsMargins(10, 4, 10, 4);
    qsoStripText_ = new QLabel(qsoStrip_);
    qsoStripText_->setWordWrap(true);
    lay->addWidget(qsoStripText_, 1);

    // No focus on these buttons: the space bar must keep keying PTT.
    btnQsoYes_ = new QPushButton(tr("Yes, log it"), qsoStrip_);
    btnQsoNo_ = new QPushButton(tr("No"), qsoStrip_);
    btnQsoDismiss_ = new QPushButton(tr("OK"), qsoStrip_);
    for (QPushButton* b : {btnQsoYes_, btnQsoNo_, btnQsoDismiss_}) {
        b->setFocusPolicy(Qt::NoFocus);
        lay->addWidget(b);
    }
    connect(btnQsoYes_, &QPushButton::clicked, this, &MainWindow::onQsoYes);
    connect(btnQsoNo_, &QPushButton::clicked, this, &MainWindow::onQsoNo);
    connect(btnQsoDismiss_, &QPushButton::clicked, this, &MainWindow::hideQsoStrip);
    qsoStrip_->hide();
    qsoPulse_ = new QTimer(this);
    qsoPulse_->setInterval(450);
    connect(qsoPulse_, &QTimer::timeout, this, [this]() {
        ++qsoPulseCount_;
        setQsoStripLook(qsoPulseCount_ % 2 == 0);
        if (qsoPulseCount_ >= 14) { qsoPulse_->stop(); setQsoStripLook(true); }   // about 6 s, then steady
    });
    setQsoStripLook(true);

    int at = ui->rootLayout->indexOf(ui->footerLayout);
    if (at < 0) at = ui->rootLayout->count();
    ui->rootLayout->insertWidget(at, qsoStrip_);
}

// The strip is meant to be noticed: amber frame, larger bold text.
void MainWindow::setQsoStripLook(bool bright)
{
    const char* border = bright ? "#F2B134" : "#7A5A1E";
    qsoStrip_->setStyleSheet(QStringLiteral(
        "QFrame#qsoStrip{background:#2A2210;border:2px solid %1;border-radius:6px;}"
        "QLabel{color:#FFE9B8;font-size:15px;font-weight:bold;}").arg(QLatin1String(border)));
}

void MainWindow::hideQsoStrip()
{
    if (qsoPulse_) qsoPulse_->stop();
    qsoPending_ = false;
    if (qsoStrip_) qsoStrip_->hide();
}

void MainWindow::showQsoPrompt(const QsoNew& n)
{
    qsoPending_ = true;                     // a newer question replaces an older one
    qsoPendingRec_ = n;
    QString who = n.call;
    if (!n.name.trimmed().isEmpty()) who += QStringLiteral(" (") + n.name.trimmed() + QLatin1Char(')');
    qsoStripText_->setText(tr("Log QSO with %1?").arg(who));
    btnQsoYes_->show();
    btnQsoNo_->show();
    btnQsoDismiss_->hide();
    qsoStrip_->show();
    qsoPulseCount_ = 0;
    qsoPulse_->start();
}

void MainWindow::showQsoNotice(const QString& text)
{
    qsoPending_ = false;
    qsoStripText_->setText(text);
    btnQsoYes_->hide();
    btnQsoNo_->hide();
    btnQsoDismiss_->show();
    qsoStrip_->show();
    qsoPulseCount_ = 0;
    qsoPulse_->start();
}

bool MainWindow::logQso(const QsoNew& n)
{
    QsoRepairReport rep;
    const bool ok = qsoAppend(qsoLogPath(), qsoMakeRecord(n), &rep);
    if (rep.repaired || rep.failed) {
        const QString t = rep.failed
            ? tr("The QSO log looks damaged but could not be set aside, so nothing was written.")
            : tr("The QSO log was damaged. It was set aside as %1 and a new log was started with %2 readable record(s).")
                  .arg(QFileInfo(rep.setAsidePath).fileName()).arg(rep.recovered);
        LOG_WARN("QsoLog", t.toStdString() + " (" + rep.problem.toStdString() + ")");
        showQsoNotice(t);
    }
    if (!ok) {
        LOG_WARN("QsoLog", "could not write " + qsoLogPath().toStdString());
        if (!rep.repaired && !rep.failed) showQsoNotice(tr("The QSO could not be written to the log."));
        return false;
    }
    LOG_INFO("QsoLog", "logged " + n.call.toStdString());
    refreshQsoCache();
    return true;
}

void MainWindow::onQsoYes()
{
    if (!qsoPending_) { hideQsoStrip(); return; }
    const QsoNew n = qsoPendingRec_;
    hideQsoStrip();
    logQso(n);                              // a notice (if any) is shown by logQso()
}

void MainWindow::onQsoNo()
{
    if (qsoPending_) {
        const QDate d = qsoPendingRec_.startUtc.date();
        qsoDeclined_.insert(qsoKey(qsoPendingRec_.call, d));
        if (!qsoPendingRec_.dmrId.isEmpty()) qsoDeclined_.insert(qsoKey(qsoPendingRec_.dmrId, d));
    }
    hideQsoStrip();
}

void MainWindow::refreshQsoCache()
{
    QsoParse p;
    if (qsoLoad(qsoLogPath(), &p)) {
        qsoLoggedKeys_ = qsoConfirmedKeys(p.records);
        lastHeard_->setWorked(qsoWorkedSet(p.records));
    }
}

// At start: look at the log once. A damaged one is set aside and healed, and
// you are told here and in pidroid.log.
void MainWindow::checkQsoLogAtStart()
{
    QsoParse p;
    QsoRepairReport rep;
    if (!qsoLoad(qsoLogPath(), &p, &rep)) return;
    qsoLoggedKeys_ = qsoConfirmedKeys(p.records);
    lastHeard_->setWorked(qsoWorkedSet(p.records));
    if (rep.repaired || rep.failed) {
        const QString t = rep.failed
            ? tr("The QSO log looks damaged but could not be set aside; it was left as it is.")
            : tr("The QSO log was damaged. It was set aside as %1 and a new log was started with %2 readable record(s). "
                 "Sort out the old file yourself if you need it.")
                  .arg(QFileInfo(rep.setAsidePath).fileName()).arg(rep.recovered);
        LOG_WARN("QsoLog", t.toStdString() + " (" + rep.problem.toStdString() + ")");
        showQsoNotice(t);
    }
}

QsoNew MainWindow::makeQsoFor(const QString& call, const QString& dmrId, const QString& dest,
                              const QDateTime& startUtc, const QDateTime& endUtc) const
{
    QsoNew n;
    n.myCall = AppConfig::instance().callsign().trimmed().toUpper();
    n.call = call.trimmed().toUpper();
    n.dest = dest;
    n.reflector = linkedReflector_;
    n.dmr = dmr_;
    n.dmrId = dmr_ ? dmrId : QString();
    n.startUtc = startUtc.isValid() ? startUtc : QDateTime::currentDateTimeUtc();
    n.endUtc = endUtc.isValid() ? endUtc : QDateTime::currentDateTimeUtc();
    if (dmr_ && !dmrId.isEmpty()) {
        DmrUser du;
        bool ok = false;
        const quint32 id = dmrId.toUInt(&ok);
        if (ok && dmrDir_->cached(id, &du) && du.callsign.toUpper() == n.call)
            n.name = du.name;
    }
    return n;
}

// A click on a callsign in Last Heard: a small menu.
void MainWindow::onLastHeardClicked(const QString& shown, const QString& rawId, const QString& dest,
                                    const QDateTime& startUtc, const QDateTime& endUtc,
                                    bool isTx, const QPoint& globalPos)
{
    const QString base = LastHeardWidget::baseCall(shown);
    const bool numericId = dmr_ && !rawId.isEmpty() && rawId.trimmed().toUInt() != 0
                           && QString::number(rawId.trimmed().toUInt()) == rawId.trimmed();
    const QString dmrId = numericId ? rawId.trimmed() : QString();

    QsoParse p;
    QList<QsoRecord> hist;
    if (qsoLoad(qsoLogPath(), &p)) hist = qsoHistory(p.records, base.isEmpty() ? shown : base, dmrId);

    const QDate day = (startUtc.isValid() ? startUtc : QDateTime::currentDateTimeUtc()).date();
    const bool loggedToday = !base.isEmpty()
        && (qsoLoggedKeys_.contains(qsoKey(base, day)) || (!dmrId.isEmpty() && qsoLoggedKeys_.contains(qsoKey(dmrId, day))));

    QMenu menu(this);
    QAction* qrz = menu.addAction(base.isEmpty() ? tr("Look up on QRZ") : tr("Look up %1 on QRZ").arg(base));
    qrz->setEnabled(!base.isEmpty());

    const bool ownStation = (!base.isEmpty() && base == AppConfig::instance().callsign().trimmed().toUpper())
                            || (dmr_ && !dmrId.isEmpty() && dmrId == QString::number(AppConfig::instance().dmrId()));
    QAction* log = menu.addAction(tr("Log QSO with this station"));
    if (ownStation) {
        log->setText(tr("This is your own station"));
        log->setEnabled(false);
    } else if (isTx || base.isEmpty() || loggingOff()) {
        log->setEnabled(false);
    } else if (loggedToday) {
        log->setText(tr("Already logged today"));
        log->setEnabled(false);
    }

    QAction* prev = menu.addAction(hist.isEmpty() ? tr("No previous contacts in the log")
                                                  : tr("Previous contacts (%1)").arg(hist.size()));
    prev->setEnabled(!hist.isEmpty());

    QAction* chosen = menu.exec(globalPos);
    if (!chosen) return;

    if (chosen == qrz) {
        const QUrl url(QStringLiteral("https://www.qrz.com/db/") + base);
        if (QDesktopServices::openUrl(url)) LOG_INFO("LastHeard", "opened QRZ page for " + base.toStdString());
        else LOG_WARN("LastHeard", "could not open browser for " + base.toStdString());
    } else if (chosen == log) {
        QsoNew n = makeQsoFor(base, dmrId, dest, startUtc, endUtc);
        showQsoPrompt(n);                   // the same strip: one more look, then Yes
    } else if (chosen == prev) {
        QDialog dlg(this);
        dlg.setWindowTitle(tr("Previous contacts with %1").arg(base.isEmpty() ? shown : base));
        dlg.resize(fittedSize(this, QSize(720, 300)));
        auto* lay = new QVBoxLayout(&dlg);
        auto* t = new QTableWidget(hist.size(), 7, &dlg);
        t->setHorizontalHeaderLabels(QStringList() << tr("Date (UTC)") << tr("Start") << tr("Dur (s)")
                                                    << tr("To") << tr("Reflector") << tr("Mode") << tr("Kind"));
        t->setEditTriggers(QAbstractItemView::NoEditTriggers);
        t->verticalHeader()->setVisible(false);
        t->horizontalHeader()->setStretchLastSection(true);
        for (int i = 0; i < hist.size(); ++i) {
            const QsoRecord& r = hist[i];
            const QDateTime on = r.startUtc(), off = r.endUtc();
            const QStringList cells = QStringList()
                << (on.isValid() ? on.toString("yyyy-MM-dd") : r.get("QSO_DATE"))
                << (on.isValid() ? on.toString("HH:mm:ss") : r.get("TIME_ON"))
                << ((on.isValid() && off.isValid()) ? QString::number(on.secsTo(off)) : QString())
                << r.get("APP_PIDROID_TO") << r.get("APP_PIDROID_REFLECTOR") << r.get("SUBMODE")
                << (r.confirmed() ? tr("QSO") : tr("heard"));
            for (int c = 0; c < cells.size(); ++c) t->setItem(i, c, new QTableWidgetItem(cells[c]));
        }
        t->resizeColumnsToContents();
        lay->addWidget(t, 1);
        auto* row = new QHBoxLayout;
        row->addStretch(1);
        auto* close = new QPushButton(tr("Close"), &dlg);
        row->addWidget(close);
        lay->addLayout(row);
        connect(close, &QPushButton::clicked, &dlg, &QDialog::accept);
        dlg.exec();
    }
}

namespace {
// Find a help document (QuickStart.html / UsersManual.html). The docs folder sits
// next to the build folder in the install tree: <tree>/docs.
QString findHelpDoc(const QString& name)
{
    const QString app = QCoreApplication::applicationDirPath();
    const QStringList dirs = { app + "/../docs", app + "/../../docs", app + "/docs",
                               QDir::homePath() + "/dev/pidroid/current/docs" };
    for (const QString& d : dirs) {
        const QFileInfo fi(d + "/" + name);
        if (fi.isFile()) return fi.canonicalFilePath();
    }
    return QString();
}
} // namespace

void MainWindow::onHelpClicked()
{
    // Help window: About text plus buttons that open the built-in documents.
    // Non-modal, so the main window keeps working (space-bar PTT ignores keys
    // while another PiDroid window is active, see eventFilter()).
    QDialog* dlg = new QDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(tr("PiDroid Help"));
    QVBoxLayout* lay = new QVBoxLayout(dlg);

    QLabel* about = new QLabel(dlg);
    about->setTextFormat(Qt::RichText);
    about->setText(tr("<b>PiDroid v%1</b><br>"
                      "YSF and DMR digital voice client for the Raspberry Pi.<br>"
                      "By K5GDE and N5RWK.<br><br>"
                      "Keyboard: hold the space bar to talk.<br>"
                      "Check for updates: coming soon.<br><br>"
                      "Free software under the GNU GPL, version 2 or later, with no warranty.<br>"
                      "Amateur radio software: not a certified emergency<br>"
                      "communications system.")
                       .arg(QStringLiteral(PIDROID_VERSION)));
    lay->addWidget(about);

    QHBoxLayout* row = new QHBoxLayout;
    QPushButton* btnQs = new QPushButton(tr("Quick Start Guide"), dlg);
    QPushButton* btnUm = new QPushButton(tr("Users Manual"), dlg);
    QPushButton* btnClose = new QPushButton(tr("Close"), dlg);
    row->addWidget(btnQs);
    row->addWidget(btnUm);
    row->addStretch(1);
    row->addWidget(btnClose);
    lay->addLayout(row);

    auto openDoc = [this](const QString& file, const QString& title) {
        const QString path = findHelpDoc(file);
        if (path.isEmpty()) {
            QMessageBox::warning(this, tr("PiDroid Help"),
                tr("The document %1 was not found.\n"
                   "Look in the docs folder of your PiDroid install, or reinstall PiDroid.").arg(file));
            return;
        }
        QDialog* v = new QDialog(this);
        v->setAttribute(Qt::WA_DeleteOnClose);
        v->setWindowTitle(title);
        v->resize(fittedSize(this, QSize(880, 700)));
        QVBoxLayout* vl = new QVBoxLayout(v);
        QTextBrowser* br = new QTextBrowser(v);
        br->setSource(QUrl::fromLocalFile(path));
        vl->addWidget(br);
        QPushButton* close = new QPushButton(tr("Close"), v);
        connect(close, &QPushButton::clicked, v, &QDialog::close);
        vl->addWidget(close, 0, Qt::AlignRight);
        v->show();
    };
    connect(btnQs, &QPushButton::clicked, dlg, [=]() { openDoc(QStringLiteral("QuickStart.html"), tr("Quick Start Guide")); });
    connect(btnUm, &QPushButton::clicked, dlg, [=]() { openDoc(QStringLiteral("UsersManual.html"), tr("Users Manual")); });
    connect(btnClose, &QPushButton::clicked, dlg, &QDialog::close);
    dlg->show();
}

void MainWindow::onStatusMessage(const QString& msg) { ui->txtLog->append(msg); }

void MainWindow::onTxStateChanged(bool active)
{
    txActive_ = active;
    if (!active) lastTxEnd_ = QDateTime::currentDateTimeUtc();
    ui->lblTx->setText(active ? tr("TX: active") : tr("TX: idle"));
    if (active) lastHeard_->begin(AppConfig::instance().callsign(), tr("TX"), true);
    else        lastHeard_->end();
    levelMeter_->setMode(active ? DialMeter::Mode::Tx : DialMeter::Mode::Idle);
    if (!active) {
        levelMeter_->reset();   // nothing else feeds the meter once TX stops
        ui->lblAlcGain->setText(tr("ALC: --"));
    }
}

void MainWindow::onRxStateChanged(bool active)
{
    ui->lblRx->setText(active ? tr("RX: active") : tr("RX: idle"));
    if (!active)
        flushRxQso();   // RX suspended (PTT) or unlinked: close any open record
    if (!active && levelMeter_->mode() != DialMeter::Mode::Tx)
        lastHeard_->end();
}

void MainWindow::onCallInfoUpdated(const QString& src,
                                   const QString& dst,
                                   uint8_t        callMode)
{
    if (rxCall_ != src.trimmed()) {         // header of a new talker
        flushRxQso();
        rxCall_  = src.trimmed();
        rxStart_ = QDateTime::currentDateTimeUtc();
    }
    rxDest_ = dst.trimmed();
    // DMR ID 0 means the call was joined mid-stream and no header was seen.
    const bool noId = dmr_ && rxCall_ == QLatin1String("0");
    lastHeard_->begin(noId ? tr("unknown") : src, dst);
    if (dmr_ && !noId) {
        bool ok = false;
        const quint32 id = rxCall_.toUInt(&ok);
        if (ok) dmrDir_->lookup(id);        // answer arrives in onDmrUserFound()
    }
    if (!pendingAlias_.isEmpty()) {
        if (dmr_ && pendingAliasAt_.secsTo(QDateTime::currentDateTimeUtc()) <= 10) {
            rxAlias_ = pendingAlias_;
            lastHeard_->setAlias(rxAlias_);
        }
        pendingAlias_.clear();
    }
    const QString modeStr = (callMode == YSF_CM_INDIVIDUAL)
                             ? (dmr_ ? tr("Private") : tr("Individual"))
                             : tr("Group");
    ui->lblCallInfo->setText(
        tr("Call: %1 \u2192 %2 (%3)").arg(src, dst, modeStr));
}

void MainWindow::onConnectionInfo(const QString& host,
                                  quint16        port,
                                  quint16        localPort)
{
    ui->lblConnectionInfo->setText(
        tr("Connection: %1:%2 (local port %3)")
            .arg(host).arg(port).arg(localPort));
}

void MainWindow::onConnectionHealthChanged(bool registered, int staleSeconds)
{
    registered_ = registered;
    if (registered) connectTimer_->stop();
    if (!registered)
        return;     // still registering: the "Connecting..." light stays

    if (staleSeconds <= 15) {
        // Keepalive is every 5s; allow a couple of missed round-trips
        // before flagging the link as stale rather than just briefly slow.
        // A replay of a recording (PIDROID_RX_REPLAY) is not a live link: say so.
        const bool replay = dmr_ && !qEnvironmentVariableIsEmpty("PIDROID_RX_REPLAY");
        connLight_->setState(StatusLight::State::Ok);
        connLight_->setText(replay ? tr("Replay (not live)") : tr("Connected"));
    } else {
        connLight_->setState(StatusLight::State::Error);
        connLight_->setText(tr("No response (%1s)").arg(staleSeconds));
    }
}

void MainWindow::onAudioLevelUpdated(float rawRmsDbfs, float alcGain)
{
    // A level event queued from the mic thread can arrive just after PTT is
    // released. Ignore it, or it would put the meter back in Tx mode (red)
    // and block the receive levels.
    if (!txActive_)
        return;
    levelMeter_->setMode(DialMeter::Mode::Tx);
    levelMeter_->setLevelDbfs(rawRmsDbfs);
    ui->lblAlcGain->setText(tr("ALC: %1x").arg(alcGain, 0, 'f', 1));
}

void MainWindow::onRxLevelUpdated(float rmsDbfs)
{
    // Ignore stray RX readings while transmitting.
    if (txActive_)
        return;
    levelMeter_->setMode(DialMeter::Mode::Rx);
    levelMeter_->setLevelDbfs(rmsDbfs);
}

void MainWindow::onHardwareStatusChanged(bool connected)
{
    hwLight_->setState(connected ? StatusLight::State::Ok : StatusLight::State::Error);
    hwLight_->setText(connected ? tr("DVStick30 ready") : tr("Vocoder not found"));
}

void MainWindow::onAudioNotice(const QString& text, bool isError)
{
    ui->txtLog->append(tr("Audio: %1").arg(text));
    if (!audioNotices_.contains(text))
        audioNotices_.append(text);
    audioNoticeError_ = audioNoticeError_ || isError;
    lblAudioNotice_->setStyleSheet(audioNoticeError_
        ? "color: #F0524F;" : "color: #F5B942;");
    lblAudioNotice_->setText(audioNotices_.join("  |  "));
    lblAudioNotice_->setVisible(true);
}

void MainWindow::clearAudioNotices()
{
    audioNotices_.clear();
    audioNoticeError_ = false;
    lblAudioNotice_->clear();
    lblAudioNotice_->setVisible(false);
}

// ---------------------------------------------------------------------------
// Reflector picker. Choosing an entry stores host/port in AppConfig and
// pidroid.ini, so the next Link (and the next start) uses it. The dropdown is
// locked while linked: Unlink, pick, Link.
// ---------------------------------------------------------------------------
void MainWindow::populateReflectorCombo()
{
    QComboBox* cb = ui->cmbReflector;
    const QString typed = cb->currentText();
    const bool typing = cb->lineEdit()->hasFocus();
    const QVector<YsfReflector>& list = reflectors_->reflectors();

    cb->blockSignals(true);
    cb->clear();
    for (int i = 0; i < list.size(); ++i)
        cb->addItem(list[i].displayText(), i);
    cb->blockSignals(false);

    if (QCompleter* comp = cb->completer()) {
        comp->setCompletionMode(QCompleter::PopupCompletion);
        comp->setCaseSensitivity(Qt::CaseInsensitive);
        comp->setFilterMode(Qt::MatchContains);
    }
    cb->lineEdit()->setPlaceholderText(
        list.isEmpty() ? tr("Downloading reflector list...")
                       : tr("Type to search %1 reflectors...").arg(list.size()));
    cb->setToolTip(list.isEmpty()
        ? tr("The reflector list is being downloaded.")
        : tr("%1 reflectors. Type part of a name or number to search, or pick from the list.")
              .arg(list.size()));

    if (typing)
        cb->setEditText(typed);     // do not clobber a search in progress
    else
        syncReflectorSelection();
}

void MainWindow::syncReflectorSelection()
{
    AppConfig& cfg = AppConfig::instance();
    QComboBox* cb = ui->cmbReflector;
    const int match = reflectors_->indexOfHostPort(cfg.host(), cfg.port());

    cb->blockSignals(true);
    if (match >= 0) {
        cb->setCurrentIndex(match);
    } else if (cfg.host().trimmed().isEmpty()) {
        cb->setCurrentIndex(-1);    // nothing chosen yet (a new install)
        cb->clearEditText();
    } else {
        cb->setCurrentIndex(-1);    // custom host (set in Settings)
        cb->setEditText(QStringLiteral("%1:%2").arg(cfg.host()).arg(cfg.port()));
    }
    cb->blockSignals(false);
}

void MainWindow::onReflectorChosen(int index)
{
    bool ok = false;
    const int ri = ui->cmbReflector->itemData(index).toInt(&ok);
    const QVector<YsfReflector>& list = reflectors_->reflectors();
    if (!ok || ri < 0 || ri >= list.size())
        return;

    AppConfig& cfg = AppConfig::instance();
    cfg.setHost(list[ri].host);
    cfg.setPort(list[ri].port);
    cfg.save();
    LOG_INFO("MainWindow", "reflector chosen: " +
        list[ri].id.toStdString() + " " + list[ri].name.toStdString() +
        " -> " + list[ri].host.toStdString() + ":" +
        std::to_string(list[ri].port));
    ui->btnPtt->setFocus();     // so the space bar keys the transmitter
}

// ---------------------------------------------------------------------------
// Mode switching. The mode buttons call requestMode(): it checks, asks before
// unlinking, then switchMode() changes the mode in place. The pipeline reads
// the mode at each Link and re-initializes the vocoder if it changed, so no
// restart is needed. The mode is saved so the next start remembers it.
// ---------------------------------------------------------------------------
void MainWindow::requestMode(bool toDmr)
{
    if (toDmr == dmr_) {
        updateModeButtons();                // the button toggled itself; undo
        return;
    }
    const QString name = toDmr ? tr("DMR") : tr("YSF");

    if (toDmr && AppConfig::instance().dmrId() == 0) {
        QMessageBox::warning(this, tr("DMR ID needed"),
            tr("Enter your DMR ID in Settings (DMR tab) first, then switch to DMR."));
        updateModeButtons();
        return;
    }
    if (linked_) {
        if (QMessageBox::question(this, tr("Switch mode"),
                tr("Unlink and switch to %1?").arg(name),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes)
            != QMessageBox::Yes) {
            updateModeButtons();
            return;
        }
        onDisconnectClicked();
    }
    switchMode(toDmr);
}

void MainWindow::switchMode(bool toDmr)
{
    dmr_ = toDmr;
    AppConfig& cfg = AppConfig::instance();
    cfg.setMode(toDmr ? Mode::Dmr : Mode::Ysf);
    cfg.save();
    LOG_INFO("MainWindow", "mode switched to " + cfg.modeName().toStdString());

    applyModeUi();
    lastHeard_->clearAll();                 // one list per mode, never mixed
    hideQsoStrip();
    pendingAlias_.clear();
    ui->lblCallInfo->setText(tr("Call: --"));
    if (!dmr_) {
        syncReflectorSelection();           // back to the reflector box
        if (reflectors_->cacheIsStale())
            reflectors_->refresh();
    } else if (tgList_ && tgList_->cacheIsStale()) {
        tgList_->refresh();
    }
    ui->btnPtt->setFocus();
}

// ---------------------------------------------------------------------------
// Mode widgets. buildModeUi() creates them once; applyModeUi() shows the
// current mode in them and can be called again at every switch. In DMR the
// YSF reflector box is hidden and a read-only line names the master and
// talkgroup.
// ---------------------------------------------------------------------------
QString MainWindow::masterName() const
{
    const AppConfig& c = AppConfig::instance();
    QString master = c.dmrHost();
    static const QString tail = QStringLiteral(".master.brandmeister.network");
    if (master.endsWith(tail, Qt::CaseInsensitive)) {
        const QString n = master.left(master.size() - tail.size());
        bool ok = false;
        n.toUInt(&ok);
        master = ok ? QStringLiteral("BrandMeister %1").arg(n)
                    : QStringLiteral("BrandMeister");
    }
    return master;
}

QString MainWindow::masterSummary() const
{
    const AppConfig& c = AppConfig::instance();
    const QString master = masterName();
    const QString tgName = tgList_ ? tgList_->nameFor(c.dmrTalkgroup()) : QString();
    const QString tg = c.dmrTalkgroup() == 0
        ? tr("static talkgroups")
        : (tgName.isEmpty() ? tr("TG %1").arg(c.dmrTalkgroup())
                            : tr("TG %1 %2").arg(c.dmrTalkgroup()).arg(tgName));
    return master + QStringLiteral("  \u00B7  ") + tg;
}

void MainWindow::updateMasterLabel()
{
    if (lblMaster_)
        lblMaster_->setText(masterName());
    showTalkgroup();
}

// Fills the TG box: the favorites first, then every talkgroup of the
// BrandMeister list (a number already shown as a favorite is not repeated).
void MainWindow::populateTalkgroupCombo()
{
    if (!cmbTalkgroup_)
        return;
    struct Preset { quint32 id; const char* name; };
    static const Preset presets[] = {
        {0, "static talkgroups only"}, {91, "Worldwide"}, {93, "North America"},
        {3100, "USA"}, {3148, "Texas"}, {310, "TAC 310"}, {9, "Local"},
        {9990, "Parrot (private call)"} };

    {
        QSignalBlocker block(cmbTalkgroup_);
        cmbTalkgroup_->clear();
        QSet<quint32> shown;
        for (const Preset& p : presets) {
            cmbTalkgroup_->addItem(p.id == 0 ? tr("0 (%1)").arg(tr(p.name))
                                             : QStringLiteral("%1  %2").arg(p.id).arg(tr(p.name)),
                                   p.id);
            shown.insert(p.id);
        }
        if (tgList_ && !tgList_->groups().isEmpty()) {
            cmbTalkgroup_->insertSeparator(cmbTalkgroup_->count());
            for (const DmrTalkgroup& t : tgList_->groups()) {
                if (shown.contains(t.id))
                    continue;
                cmbTalkgroup_->addItem(DmrTalkgroups::displayText(t.id, t.name), t.id);
            }
        }
    }
    showTalkgroup();
}

// Shows the saved talkgroup in the box without triggering a change.
void MainWindow::showTalkgroup()
{
    if (!cmbTalkgroup_)
        return;
    const quint32 tg = AppConfig::instance().dmrTalkgroup();
    QSignalBlocker block(cmbTalkgroup_);
    const int i = cmbTalkgroup_->findData(tg);
    if (i >= 0)
        cmbTalkgroup_->setCurrentIndex(i);
    else
        cmbTalkgroup_->setEditText(QString::number(tg));
}

// The talkgroup box was used (item picked, or a number typed and Enter).
// A new talkgroup is saved. While linked, PiDroid logs out and back in so
// the master sees the new talkgroup.
void MainWindow::onTalkgroupChosen()
{
    AppConfig& cfg = AppConfig::instance();
    const QString text = cmbTalkgroup_->currentText().trimmed();
    int n = 0;
    while (n < text.size() && text.at(n).isDigit())
        ++n;
    bool ok = false;
    quint32 tg = text.left(n).toUInt(&ok);
    if (n == 0 && !text.isEmpty()) {
        // Typed a name, not a number: take the first talkgroup containing it.
        for (int i = 0; i < cmbTalkgroup_->count(); ++i) {
            if (cmbTalkgroup_->itemText(i).contains(text, Qt::CaseInsensitive)
                && cmbTalkgroup_->itemData(i).isValid()) {
                tg = cmbTalkgroup_->itemData(i).toUInt(&ok);
                break;
            }
        }
    }
    if (!ok || tg > 0xFFFFFFu) {
        showTalkgroup();                    // not a talkgroup: put the old one back
        return;
    }
    if (tg == cfg.dmrTalkgroup()) {
        showTalkgroup();                    // tidy the text, nothing to change
        return;
    }
    cfg.setDmrTalkgroup(tg);
    cfg.save();
    LOG_INFO("MainWindow", "talkgroup changed to " + std::to_string(tg));
    showTalkgroup();
    ui->btnPtt->setFocus();
    if (dmr_ && linked_) {
        onDisconnectClicked();
        QTimer::singleShot(600, this, [this] {
            if (dmr_ && !linked_)
                onConnectClicked();
        });
    }
}

void MainWindow::buildModeUi()
{
    // Mode badge beside the logo.
    lblModeBadge_ = new QLabel(this);
    lblModeBadge_->setAlignment(Qt::AlignCenter);
    ui->headerLayout->insertWidget(1, lblModeBadge_, 0, Qt::AlignVCenter);

    // Mode buttons in the bottom row, after QSO Log: the current mode is lit.
    auto makeBtn = [this](const QString& text, const char* litColor, const char* litText) {
        QPushButton* b = new QPushButton(text, this);
        b->setCheckable(true);
        b->setStyleSheet(QStringLiteral(
            "QPushButton:checked { background:%1; color:%2; font-weight:bold; }")
            .arg(QLatin1String(litColor), QLatin1String(litText)));
        return b;
    };
    btnModeYsf_   = makeBtn(tr("YSF"),    "#14A89A", "#06201C");
    btnModeDmr_   = makeBtn(tr("DMR"),    "#F5B942", "#1A1204");
    btnModeDstar_ = new QPushButton(tr("D-STAR"), this);
    btnModeDstar_->setEnabled(false);
    btnModeDstar_->setToolTip(tr("D-STAR is not available yet."));
    btnModeYsf_->setToolTip(tr("Switch to YSF (System Fusion reflectors)."));
    btnModeDmr_->setToolTip(tr("Switch to DMR (BrandMeister)."));
    ui->footerLayout->insertSpacing(4, 16);
    ui->footerLayout->insertWidget(5, btnModeYsf_);
    ui->footerLayout->insertWidget(6, btnModeDmr_);
    ui->footerLayout->insertWidget(7, btnModeDstar_);
    connect(btnModeYsf_, &QPushButton::clicked, this, [this] { requestMode(false); });
    connect(btnModeDmr_, &QPushButton::clicked, this, [this] { requestMode(true); });

    // The read-only master line that stands in for the reflector box in DMR.
    lblMaster_ = new QLabel(this);
    lblMaster_->setProperty("role", "big");
    lblMaster_->setStyleSheet(QStringLiteral("font-size:16px;"));
    lblMaster_->setToolTip(tr("The BrandMeister master. Change it in Settings, DMR tab."));
    ui->reflectorLayout->insertWidget(1, lblMaster_, 1);

    // Talkgroup: pick a common one or type any number, then press Enter.
    lblTalkgroup_ = new QLabel(tr("TG"), this);
    lblTalkgroup_->setProperty("role", "title");
    cmbTalkgroup_ = new QComboBox(this);
    cmbTalkgroup_->setEditable(true);
    cmbTalkgroup_->setInsertPolicy(QComboBox::NoInsert);
    cmbTalkgroup_->setMinimumWidth(190);
    cmbTalkgroup_->setMaxVisibleItems(20);
    // Typing part of a name or number narrows the list (popup of matches).
    QCompleter* tgCompleter = new QCompleter(cmbTalkgroup_->model(), cmbTalkgroup_);
    tgCompleter->setCompletionMode(QCompleter::PopupCompletion);
    tgCompleter->setFilterMode(Qt::MatchContains);
    tgCompleter->setCaseSensitivity(Qt::CaseInsensitive);
    cmbTalkgroup_->setCompleter(tgCompleter);
    // The items (favorites first, then the whole BrandMeister list) are filled
    // in by populateTalkgroupCombo() once the list is loaded.
    cmbTalkgroup_->setToolTip(tr("Talkgroup. Pick one, or type a number or part of a name "
                                 "(for example Texas) and press Enter. "
                                 "While logged in, a change logs out and back in."));
    btnTgUpdate_ = new QToolButton(this);
    btnTgUpdate_->setText(QStringLiteral("\u21BB"));
    btnTgUpdate_->setAutoRaise(true);
    btnTgUpdate_->setToolTip(tr("Update the talkgroup list from BrandMeister now."));
    connect(btnTgUpdate_, &QToolButton::clicked, this, [this] {
        btnTgUpdate_->setToolTip(tr("Updating the talkgroup list..."));
        tgList_->refresh();
    });
    ui->reflectorLayout->insertWidget(2, lblTalkgroup_, 0);
    ui->reflectorLayout->insertWidget(3, cmbTalkgroup_, 0);
    ui->reflectorLayout->insertWidget(4, btnTgUpdate_, 0);
    populateTalkgroupCombo();
    connect(cmbTalkgroup_, QOverload<int>::of(&QComboBox::activated),
            this, &MainWindow::onTalkgroupChosen);
    connect(cmbTalkgroup_->lineEdit(), &QLineEdit::returnPressed,
            this, &MainWindow::onTalkgroupChosen);
}

void MainWindow::updateModeButtons()
{
    if (btnModeYsf_) btnModeYsf_->setChecked(!dmr_);
    if (btnModeDmr_) btnModeDmr_->setChecked(dmr_);
}

void MainWindow::applyModeUi()
{
    lblModeBadge_->setText(dmr_ ? tr("DMR") : tr("YSF"));
    lblModeBadge_->setStyleSheet(dmr_
        ? QStringLiteral("background:#F5B942; color:#1A1204; border-radius:12px;"
                         " padding:3px 16px; font-size:16px; font-weight:bold;")
        : QStringLiteral("background:#14A89A; color:#06201C; border-radius:12px;"
                         " padding:3px 16px; font-size:16px; font-weight:bold;"));
    lblModeBadge_->setToolTip(dmr_
        ? tr("PiDroid is in DMR mode (BrandMeister).")
        : tr("PiDroid is in YSF mode (System Fusion reflectors)."));
    updateModeButtons();

    // The title is the same in every mode; the mode badge shows which one.
    setWindowTitle(QStringLiteral("PiDroid v") + QStringLiteral(PIDROID_VERSION));

    ui->lblReflectorTitle->setText(dmr_ ? tr("MASTER") : tr("REFLECTOR"));
    ui->cmbReflector->setVisible(!dmr_);
    lblMaster_->setVisible(dmr_);
    lblTalkgroup_->setVisible(dmr_);
    cmbTalkgroup_->setVisible(dmr_);
    btnTgUpdate_->setVisible(dmr_);
    updateMasterLabel();

    ui->btnConnect->setToolTip(dmr_ ? tr("Log in to the BrandMeister master shown.")
                                    : tr("Link to the reflector shown in the box."));
    ui->btnDisconnect->setToolTip(dmr_ ? tr("Log out of the master.")
                                       : tr("Unlink from the reflector."));
    ui->btnSettings->setToolTip(dmr_
        ? tr("Your callsign, DMR ID, password, master and audio devices.")
        : tr("Your callsign, audio devices and default reflector."));
    connLight_->setToolTip(dmr_
        ? tr("Link to the master: grey = not logged in, amber = logging in, green = connected, red = no reply.")
        : tr("Link to the reflector: grey = not linked, amber = connecting, green = linked, red = no reply."));

    ui->btnPtt->setEnabled(true);
    ui->btnPtt->setToolTip(dmr_
        ? tr("Hold to talk on the talkgroup shown. Holding the space bar does the same.")
        : tr("Hold to talk. Holding the space bar does the same."));
    updateLinkControls();
}

void MainWindow::updateLinkControls()
{
    ui->btnConnect->setEnabled(!linked_);
    ui->btnDisconnect->setEnabled(linked_);
    ui->cmbReflector->setEnabled(!linked_);   // hidden in DMR mode
}

} // namespace PiDroid
