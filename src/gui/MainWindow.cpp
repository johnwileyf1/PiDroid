// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "app/Version.h"
#include "gui/MainWindow.h"
#include "ui_MainWindow.h"
#include "core/PipelineController.h"
#include "app/AppConfig.h"
#include "gui/SettingsDialog.h"
#include "gui/DialMeter.h"
#include "gui/StatusLight.h"
#include "gui/LastHeardWidget.h"
#include "gui/QsoLogDialog.h"
#include "gui/LogoBadge.h"
#include "gui/DashboardTheme.h"
#include "ysf/YSFDefines.h"
#include "ysf/YsfReflectorList.h"
#include "utils/LogMacros.h"

#include <QTimer>
#include <QString>
#include <QLabel>
#include <QComboBox>
#include <QCheckBox>
#include <QApplication>
#include <QKeyEvent>
#include <QTextEdit>
#include <QMessageBox>
#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QTextBrowser>
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>
#include <QStringList>
#include <QUrl>
#include <QCompleter>
#include <QLineEdit>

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
    setWindowIcon(LogoBadge::makeIcon(128));
    setStyleSheet(Theme::styleSheet());

    connectTimer_ = new QTimer(this);
    connectTimer_->setSingleShot(true);
    connect(connectTimer_, &QTimer::timeout, this, [this] {
        if (!registered_) {
            connLight_->setState(StatusLight::State::Error);
            connLight_->setText(tr("No reply from reflector"));
        }
    });
    connect(ui->btnToggleLog, &QPushButton::toggled, this, [this](bool on) {
        ui->txtLog->setVisible(on);
        ui->btnToggleLog->setText(on ? tr("Hide log") : tr("Show log"));
    });

    // Load configuration (no UI fields to populate anymore)
    AppConfig::instance().load();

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
    if (reflectors_->cacheIsStale())
        QTimer::singleShot(3000, reflectors_, [this] { reflectors_->refresh(); });
    updateLinkControls();

    // Tooltips (patch 11)
    ui->btnConnect->setToolTip(tr("Link to the reflector shown in the box."));
    ui->btnDisconnect->setToolTip(tr("Unlink from the reflector."));
    ui->btnPtt->setToolTip(tr("Hold to talk. Holding the space bar does the same."));
    ui->btnSettings->setToolTip(tr("Your callsign, audio devices and default reflector."));
    ui->btnHelp->setToolTip(tr("About PiDroid, the Quick Start Guide and the Users Manual."));
    ui->btnQsoLog->setToolTip(tr("Stations PiDroid has heard, saved as an ADIF log."));
    ui->btnToggleLog->setToolTip(tr("Show or hide PiDroid's message log."));
    ui->lblTx->setToolTip(tr("Whether you are transmitting."));
    ui->lblRx->setToolTip(tr("Whether a station is being received."));
    ui->lblAlcGain->setToolTip(tr("Automatic Level Control: the gain applied to your microphone while you transmit."));
    connLight_->setToolTip(tr("Link to the reflector: grey = not linked, amber = connecting, green = linked, red = no reply."));
    hwLight_->setToolTip(tr("DVStick30 vocoder. It must be green to transmit or hear audio."));
    levelMeter_->setToolTip(tr("Audio level: red while you transmit, green while you receive."));

    // Auto-connect on startup if configured.
    // Deferred via singleShot so the Qt event loop is running before
    // the network stack (DoH resolver) is touched.
    AppConfig& cfg = AppConfig::instance();
    if (cfg.enableAtStart() && !cfg.defaultHost().isEmpty()) {
        cfg.setHost(cfg.defaultHost());
        cfg.setPort(cfg.defaultPort());
        QTimer::singleShot(0, this, &MainWindow::onConnectClicked);
    }
}

MainWindow::~MainWindow()
{
    qApp->removeEventFilter(this);
    delete ui;
}

void MainWindow::onConnectClicked() {
    // Read directly from AppConfig
    QString callsign = AppConfig::instance().callsign();
    QString host     = AppConfig::instance().host();
    quint16 port     = AppConfig::instance().port();

    if (callsign.trimmed().isEmpty()) {
        QMessageBox::warning(this, tr("Callsign needed"),
            tr("Enter your callsign in Settings before connecting."));
        return;
    }

    clearAudioNotices();
    pipeline_->start(callsign, host, port);
    registered_ = false;
    connLight_->setState(StatusLight::State::Connecting);
    connLight_->setText(tr("Connecting..."));
    connectTimer_->start(8000);
    syncReflectorSelection();   // show what is actually being linked
    {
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
    SettingsDialog dlg(this);
    dlg.exec();  // Settings are auto-saved by dialog
    if (!linked_)
        syncReflectorSelection();   // Settings may have changed the host
}

// Called when an RX stream ends (or on unlink). Runs on the GUI thread, never
// in the audio path. Your own echo is skipped unless PIDROID_QSO_LOG_ECHO=1.
void MainWindow::flushRxQso()
{
    const QDateTime end = QDateTime::currentDateTimeUtc();
    const QString me = AppConfig::instance().callsign().trimmed().toUpper();
    const QString heard = rxCall_.trimmed().toUpper();
    const bool echoOk = qEnvironmentVariableIntValue("PIDROID_QSO_LOG_ECHO") == 1;

    if (rxStart_.isValid() && !heard.isEmpty()
        && (heard != me || echoOk)
        && rxStart_.msecsTo(end) >= 500)
        appendQsoRecord(me, heard, rxDest_, linkedReflector_, rxStart_, end);

    rxStart_ = QDateTime();
    rxCall_.clear();
    rxDest_.clear();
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
}

void MainWindow::onQsoLogClicked()
{
    QsoLogDialog dlg(this);
    dlg.exec();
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
                      "YSF digital voice client for the Raspberry Pi.<br>"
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
        v->resize(880, 700);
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
    lastHeard_->begin(src, dst);
    const QString modeStr = (callMode == YSF_CM_INDIVIDUAL)
                             ? tr("Individual") : tr("Group");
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
        connLight_->setState(StatusLight::State::Ok);
        connLight_->setText(tr("Connected"));
    } else {
        connLight_->setState(StatusLight::State::Error);
        connLight_->setText(tr("No response (%1s)").arg(staleSeconds));
    }
}

void MainWindow::onAudioLevelUpdated(float rawRmsDbfs, float alcGain)
{
    levelMeter_->setMode(DialMeter::Mode::Tx);
    levelMeter_->setLevelDbfs(rawRmsDbfs);
    ui->lblAlcGain->setText(tr("ALC: %1x").arg(alcGain, 0, 'f', 1));
}

void MainWindow::onRxLevelUpdated(float rmsDbfs)
{
    // Ignore stray RX readings while transmitting.
    if (levelMeter_->mode() == DialMeter::Mode::Tx)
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

void MainWindow::updateLinkControls()
{
    ui->btnConnect->setEnabled(!linked_);
    ui->btnDisconnect->setEnabled(linked_);
    ui->cmbReflector->setEnabled(!linked_);
}

} // namespace PiDroid
