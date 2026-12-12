// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "gui/SettingsDialog.h"
#include "gui/ScreenFit.h"
#include "ui_SettingsDialog.h"
#include "app/AppConfig.h"
#include "ysf/YsfReflectorList.h"
#include "utils/LogMacros.h"

#include <QAudioDeviceInfo>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QPointer>
#include <QThread>
#include <QComboBox>
#include <QCompleter>
#include <QLineEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTimer>
#include <QEvent>
#include <QVBoxLayout>
#include <vector>

namespace PiDroid {

class DevicePickerDialog : public QDialog
{
public:
    DevicePickerDialog(const QStringList& devices,
                       const QString& currentRaw,
                       QWidget* parent = nullptr)
        : QDialog(parent)
    {
        setWindowTitle(tr("Select Audio Device"));
        setMinimumWidth(420);
        QVBoxLayout* layout = new QVBoxLayout(this);
        QLabel* hint = new QLabel(
            tr("All available audio devices are listed below.\n"
               "Select the device you want to use."), this);
        hint->setWordWrap(true);
        layout->addWidget(hint);
        m_list = new QListWidget(this);
        m_list->addItem(tr("(system default)"));
        m_list->item(0)->setData(Qt::UserRole, QString(""));
        for (const QString& name : devices) {
            QListWidgetItem* item = new QListWidgetItem(name);
            item->setData(Qt::UserRole, name);
            m_list->addItem(item);
        }
        if (currentRaw.isEmpty()) {
            m_list->setCurrentRow(0);
        } else {
            for (int i = 0; i < m_list->count(); ++i) {
                if (m_list->item(i)->data(Qt::UserRole).toString() == currentRaw) {
                    m_list->setCurrentRow(i);
                    break;
                }
            }
        }
        layout->addWidget(m_list);
        QDialogButtonBox* buttons = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);
        connect(m_list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    }

    QString selectedDevice() const
    {
        QListWidgetItem* item = m_list->currentItem();
        if (!item) return QString();
        return item->data(Qt::UserRole).toString();
    }

private:
    QListWidget* m_list = nullptr;
};

// Select 'raw' in the combo, adding it as an extra entry if it is not listed.
static void selectDevice(QComboBox* cb, const QString& raw)
{
    const int idx = cb->findData(raw);
    if (idx != -1) {
        cb->setCurrentIndex(idx);
    } else if (!raw.isEmpty()) {
        cb->addItem(raw, raw);
        cb->setCurrentIndex(cb->count() - 1);
    } else {
        cb->setCurrentIndex(0);
    }
}

// Show the full device list and apply the user's pick to the combo.
static void pickDevice(QWidget* parent, QComboBox* cb, const QStringList& names)
{
    DevicePickerDialog dlg(names, cb->currentData().toString(), parent);
    if (dlg.exec() != QDialog::Accepted) return;
    selectDevice(cb, dlg.selectedDevice());
}

struct DeviceLists
{
    QStringList inputs;
    QStringList outputs;
    qint64      elapsedMs = 0;
};

// Plain strings only: no Qt audio objects leave this function, so it can run
// on a worker thread.
static DeviceLists enumerateDevices()
{
    DeviceLists l;
    QElapsedTimer timer;
    timer.start();
    for (const QAudioDeviceInfo& d : QAudioDeviceInfo::availableDevices(QAudio::AudioInput))
        l.inputs << d.deviceName();
    for (const QAudioDeviceInfo& d : QAudioDeviceInfo::availableDevices(QAudio::AudioOutput))
        l.outputs << d.deviceName();
    l.elapsedMs = timer.elapsed();
    return l;
}

namespace {
// A spin box that shows placeholder text for 0 ("(not set)", "(none)") rejects
// typed digits while that text is on screen. Selecting the whole field when it
// gets focus, or is clicked while showing the placeholder, means the first
// digit typed replaces the placeholder.
class SelectAllOnFocus : public QObject {
public:
    explicit SelectAllOnFocus(QSpinBox* box) : QObject(box), box_(box) {
        if (QLineEdit* le = box_->findChild<QLineEdit*>())
            le->installEventFilter(this);
    }
    bool eventFilter(QObject* o, QEvent* e) override {
        const bool placeholderShown = !box_->specialValueText().isEmpty()
                                      && box_->value() == box_->minimum();
        if (e->type() == QEvent::FocusIn
            || (e->type() == QEvent::MouseButtonPress && placeholderShown)) {
            QPointer<QSpinBox> b(box_);
            QTimer::singleShot(0, o, [b]() { if (b) b->selectAll(); });
        }
        return QObject::eventFilter(o, e);
    }
private:
    QSpinBox* box_;
};
}  // namespace

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
    , ui(new Ui::SettingsDialog)
{
    ui->setupUi(this);
    resize(fittedSize(this, size()));

    // Device lists are enumerated on a worker thread (startDeviceEnumeration)
    // so the dialog opens at once. Until they arrive each combo holds only its
    // default entry plus the currently saved device.
    ui->cmbSimpleInput->addItem(tr("(system default)"), QString(""));
    ui->cmbSimpleOutput->addItem(tr("(system default)"), QString(""));
    loadFromConfig();
    startDeviceEnumeration();

    // YSF reflector dropdown
    reflectors_ = new YsfReflectorList(this);
    reflectors_->loadCache();
    populateReflectorCombo();
    connect(ui->cmbReflector, QOverload<int>::of(&QComboBox::activated),
            this, &SettingsDialog::onReflectorChosen);
    connect(reflectors_, &YsfReflectorList::updated,
            this, &SettingsDialog::populateReflectorCombo);
    connect(reflectors_, &YsfReflectorList::refreshFailed, this,
            [this](const QString&) {
        if (reflectors_->reflectors().isEmpty())
            ui->cmbReflector->lineEdit()->setPlaceholderText(
                tr("List unavailable - enter host below"));
    });
    if (reflectors_->cacheIsStale())
        reflectors_->refresh();

    connect(ui->sliderSimpleInputVol,  &QSlider::valueChanged, this, [this](int v){
        ui->lblSimpleInputVolVal->setText(QString::number(v) + "%");
    });
    connect(ui->sliderSimpleOutputVol, &QSlider::valueChanged, this, [this](int v){
        ui->lblSimpleOutputVolVal->setText(QString::number(v) + "%");
    });
    connect(ui->btnAdvancedInput,  &QPushButton::clicked,
            this, &SettingsDialog::onAdvancedInputClicked);
    connect(ui->btnAdvancedOutput, &QPushButton::clicked,
            this, &SettingsDialog::onAdvancedOutputClicked);
    connect(ui->buttonBox, &QDialogButtonBox::accepted,
            this, &SettingsDialog::onAccepted);
    connect(ui->buttonBox, &QDialogButtonBox::rejected,
            this, &SettingsDialog::reject);

    // Tooltips (patch 11)
    ui->cmbMode->setToolTip(tr("Choose the mode PiDroid opens in, or have it ask each time. Switch modes any time with the buttons at the bottom of the main window."));
    ui->txtCallsign->setToolTip(tr("Your amateur radio callsign. Required to link."));
    new SelectAllOnFocus(ui->spinDmrId);
    new SelectAllOnFocus(ui->spinDmrTalkgroup);
    ui->spinDmrId->setToolTip(tr("Your DMR ID (the number from RadioID.net). Required to log in."));
    ui->spinDmrTalkgroup->setToolTip(tr("The talkgroup to listen to, for example 91. (none) listens only to the static talkgroups set on your BrandMeister account."));
    ui->txtDmrPassword->setToolTip(tr("Your BrandMeister hotspot security password (from your BrandMeister account). Required to log in."));
    ui->txtDmrHost->setToolTip(tr("BrandMeister master server. Host name or IP address. 3102 is an example; choose the master for your region."));
    ui->spinDmrPort->setToolTip(tr("Master port. BrandMeister Rewind masters use 54006."));
    ui->spinDmrBuffer->setToolTip(tr("Received audio queued before a DMR call starts playing. More smooths out a poor internet path but delays the start of each call."));
    ui->chkDmrConnectAtStart->setToolTip(tr("Log in to the DMR master as soon as PiDroid starts in DMR mode. Needs your DMR ID and password."));
    ui->chkDmrLookup->setToolTip(tr("Show the callsign and name for each DMR ID heard, using RadioID.net. Only the DMR ID is sent. Answers are kept on this computer for up to two weeks."));
    ui->cmbReflector->setToolTip(tr("Type part of a name or number to search, or pick from the list."));
    ui->txtHost->setToolTip(tr("Reflector host name or IP address."));
    ui->spinPort->setToolTip(tr("Reflector port. YSF reflectors normally use 42000."));
    ui->cmbSimpleInput->setToolTip(tr("Microphone used for transmit."));
    ui->cmbSimpleOutput->setToolTip(tr("Speaker or headset used for received audio."));
    ui->btnAdvancedInput->setToolTip(tr("Show every input device."));
    ui->btnAdvancedOutput->setToolTip(tr("Show every output device."));
    ui->chkUseAlc->setToolTip(tr("Automatic Level Control: evens out your microphone level."));
    ui->sliderSimpleInputVol->setToolTip(tr("Microphone volume."));
    ui->sliderSimpleOutputVol->setToolTip(tr("Speaker volume."));
    ui->txtDefaultHost->setToolTip(tr("Reflector used for Enable at Start. Host name or IP address."));
    ui->spinDefaultPort->setToolTip(tr("Port for the default reflector."));
    ui->chkEnableAtStart->setToolTip(tr("Link to the default reflector when PiDroid starts."));
}

SettingsDialog::~SettingsDialog() { delete ui; }

void SettingsDialog::setFirstRun(bool firstRun)
{
    ui->lblWelcome->setVisible(firstRun);
}

QString SettingsDialog::friendlyDeviceName(const QString& rawName)
{
    if (rawName.isEmpty()) return rawName;
    if (rawName.contains("usb-")) {
        QRegularExpression re("usb-[0-9a-fA-F]+_(.+)-[0-9a-fA-F]+\\.");
        QRegularExpressionMatch m = re.match(rawName);
        if (m.hasMatch()) {
            QString name = m.captured(1);
            name.replace('_', ' ');
            return name.trimmed();
        }
    }
    if (rawName.contains("pci-")) return "Built-in Audio";
    if (rawName.contains("bluez_")) return "Bluetooth Audio";
    return rawName;
}

bool SettingsDialog::isUsableDevice(const QString& rawName)
{
    // PulseAudio "monitor" sources capture playback, not a microphone.
    return !rawName.endsWith(".monitor");
}

void SettingsDialog::startDeviceEnumeration()
{
    // Asking PipeWire/PulseAudio for its device list is an IPC round trip and
    // can stall. Do it on a worker thread so the main window (and its meters)
    // keep running.

    // The Advanced pickers need the full lists; keep them off until they land.
    ui->btnAdvancedInput->setEnabled(false);
    ui->btnAdvancedOutput->setEnabled(false);

    QPointer<SettingsDialog> self(this);
    QThread* worker = QThread::create([self]() {
        const DeviceLists l = enumerateDevices();
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, l]() {
            if (self)
                self->applyDeviceLists(l.inputs, l.outputs, l.elapsedMs);
        }, Qt::QueuedConnection);
    });
    worker->setObjectName(QStringLiteral("SettingsEnum"));
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

void SettingsDialog::applyDeviceLists(const QStringList& inputs,
                                      const QStringList& outputs,
                                      qint64 elapsedMs)
{
    allInputNames_  = inputs;
    allOutputNames_ = outputs;

    // Refill a device combo, keeping whatever is selected right now (the saved
    // device, or a pick the user already made while the lists were loading).
    auto fill = [](QComboBox* cb, const QStringList& names) {
        const QString keep = cb->currentData().toString();
        cb->clear();
        cb->addItem(tr("(system default)"), QString(""));
        for (const QString& n : names) {
            if (!isUsableDevice(n)) continue;
            cb->addItem(friendlyDeviceName(n), n);
        }
        selectDevice(cb, keep);
    };
    fill(ui->cmbSimpleInput,  inputs);
    fill(ui->cmbSimpleOutput, outputs);

    ui->btnAdvancedInput->setEnabled(true);
    ui->btnAdvancedOutput->setEnabled(true);

    LOG_INFO("SettingsDialog",
        "device enumeration took " + std::to_string(elapsedMs) + " ms (" +
        std::to_string(inputs.size()) + " inputs, " +
        std::to_string(outputs.size()) + " outputs)");
}

void SettingsDialog::loadFromConfig()
{
    AppConfig& cfg = AppConfig::instance();
    ui->cmbMode->setCurrentIndex(cfg.startMode() == StartMode::Ysf ? 1
                               : cfg.startMode() == StartMode::Dmr ? 2 : 0);
    ui->spinDmrId->setValue(int(cfg.dmrId()));
    ui->spinDmrTalkgroup->setValue(int(cfg.dmrTalkgroup()));
    ui->txtDmrHost->setText(cfg.dmrHost());
    ui->txtDmrPassword->setText(cfg.dmrPassword());
    ui->lblDmrNote->setText(
        tr("The password is saved in the settings file (pidroid.ini) as plain "
           "text, readable only by you. Clear the box to remove it.\n"
           "The master shown is only an example. Choose the BrandMeister master "
           "for your region."));
    ui->chkDmrConnectAtStart->setChecked(cfg.dmrConnectAtStart());
    ui->spinDmrPort->setValue(cfg.dmrPort());
    ui->spinDmrBuffer->setValue(cfg.dmrRxBufferMs());
    ui->chkDmrLookup->setChecked(cfg.dmrLookup());
    ui->txtCallsign->setText(cfg.callsign());
    ui->txtHost->setText(cfg.host());
    ui->spinPort->setValue(cfg.port());

    QString inputDev  = cfg.audioInputDevice();
    QString outputDev = cfg.audioOutputDevice();

    selectDevice(ui->cmbSimpleInput,  inputDev);
    selectDevice(ui->cmbSimpleOutput, outputDev);

    ui->chkUseAlc->setChecked(cfg.useAlc());
    ui->sliderSimpleInputVol->setValue(cfg.inputVolume());
    ui->sliderSimpleOutputVol->setValue(cfg.outputVolume());
    ui->lblSimpleInputVolVal->setText(QString::number(cfg.inputVolume()) + "%");
    ui->lblSimpleOutputVolVal->setText(QString::number(cfg.outputVolume()) + "%");

    ui->txtDefaultHost->setText(cfg.defaultHost());
    ui->spinDefaultPort->setValue(cfg.defaultPort());
    ui->chkEnableAtStart->setChecked(cfg.enableAtStart());
}

void SettingsDialog::populateReflectorCombo()
{
    QComboBox* cb = ui->cmbReflector;
    const QString typed = cb->currentText();
    const QVector<YsfReflector>& list = reflectors_->reflectors();

    cb->blockSignals(true);
    cb->clear();
    for (int i = 0; i < list.size(); ++i)
        cb->addItem(list[i].displayText(), i);

    const int match = reflectors_->indexOfHostPort(
        ui->txtHost->text(), static_cast<quint16>(ui->spinPort->value()));
    cb->setCurrentIndex(match);
    if (match < 0)
        cb->setEditText(typed);
    cb->lineEdit()->setPlaceholderText(
        list.isEmpty() ? tr("Downloading reflector list...")
                       : tr("Type to search %1 reflectors...").arg(list.size()));
    cb->blockSignals(false);

    if (QCompleter* comp = cb->completer()) {
        comp->setCompletionMode(QCompleter::PopupCompletion);
        comp->setCaseSensitivity(Qt::CaseInsensitive);
        comp->setFilterMode(Qt::MatchContains);
    }
}

void SettingsDialog::onReflectorChosen(int index)
{
    bool ok = false;
    const int ri = ui->cmbReflector->itemData(index).toInt(&ok);
    const QVector<YsfReflector>& list = reflectors_->reflectors();
    if (!ok || ri < 0 || ri >= list.size())
        return;
    ui->txtHost->setText(list[ri].host);
    ui->spinPort->setValue(list[ri].port);
    LOG_INFO("SettingsDialog", "reflector chosen: " +
        list[ri].id.toStdString() + " " + list[ri].name.toStdString() +
        " -> " + list[ri].host.toStdString() + ":" +
        std::to_string(list[ri].port));
}

void SettingsDialog::onAdvancedInputClicked()
{
    pickDevice(this, ui->cmbSimpleInput, allInputNames_);
}

void SettingsDialog::onAdvancedOutputClicked()
{
    pickDevice(this, ui->cmbSimpleOutput, allOutputNames_);
}

void SettingsDialog::onAccepted()
{
    AppConfig& cfg = AppConfig::instance();
    cfg.setStartMode(ui->cmbMode->currentIndex() == 1 ? StartMode::Ysf
                   : ui->cmbMode->currentIndex() == 2 ? StartMode::Dmr
                   : StartMode::Ask);
    cfg.setDmrId(quint32(ui->spinDmrId->value()));
    cfg.setDmrTalkgroup(quint32(ui->spinDmrTalkgroup->value()));
    cfg.setDmrHost(ui->txtDmrHost->text());
    cfg.setDmrPassword(ui->txtDmrPassword->text());
    cfg.setDmrPort(static_cast<quint16>(ui->spinDmrPort->value()));
    cfg.setDmrRxBufferMs(ui->spinDmrBuffer->value());
    cfg.setDmrLookup(ui->chkDmrLookup->isChecked());
    cfg.setDmrConnectAtStart(ui->chkDmrConnectAtStart->isChecked());
    cfg.setCallsign(ui->txtCallsign->text());
    cfg.setHost(ui->txtHost->text());
    cfg.setPort(static_cast<quint16>(ui->spinPort->value()));
    cfg.setAudioInputDevice(ui->cmbSimpleInput->currentData().toString());
    cfg.setAudioOutputDevice(ui->cmbSimpleOutput->currentData().toString());
    cfg.setUseAlc(ui->chkUseAlc->isChecked());
    cfg.setInputVolume(ui->sliderSimpleInputVol->value());
    cfg.setOutputVolume(ui->sliderSimpleOutputVol->value());
    cfg.setDefaultHost(ui->txtDefaultHost->text());
    cfg.setDefaultPort(static_cast<quint16>(ui->spinDefaultPort->value()));
    cfg.setEnableAtStart(ui->chkEnableAtStart->isChecked());
    cfg.save();
    LOG_INFO("SettingsDialog", "Settings saved by user");
    accept();
}

} // namespace PiDroid
