#include "interface.h"
#include "ui_interface.h"
#include "v.h"
#include <QApplication>
#include <QAbstractSpinBox>
#include <QDesktopServices>
#include <QDir>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QMap>
#include <QSerialPortInfo>
#include <QSettings>
#include <QShortcut>
#include <QStandardPaths>
#include <QUrl>

Interface::Interface(QWidget *parent) : QMainWindow(parent), ui(new Ui::Interface) {
    ui->setupUi(this);
    setWindowIcon(QIcon(":/timer/timer.svg"));
    setWindowTitle("Таймер выступлений — ИШИТР ТПУ");
    serial = new Serial(this);
    logger = new Logs(this);
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(folder);
    timer = new TimerEngine(this, {}, folder + "/timer.ini");
    ui->Bitrate->addItem("9600"); ui->Bitrate->setEnabled(false);
    ui->statusbar->addPermanentWidget(ui->Connection);
    ui->statusbar->addPermanentWidget(ui->version);
    ui->version->setText(QString("v1.0.%1 · UART 9600 8N1").arg(BUILD_NUMBER));
    connect(this, &Interface::sendCOM, serial, &Serial::writeCOM);
    connect(this, &Interface::sendBitrate, serial, &Serial::writeBitrate);
    connect(serial, &Serial::lineReceived, this, &Interface::receiveLine);
    connect(serial, &Serial::connectionStatusChanged, this, [this](bool connected) {
        ui->Connection->setText(connected ? "COM подключён" : "COM отключён");
        ui->COMbut->setText(connected ? "Отключить" : "Подключить");
        ui->Connection->setStyleSheet(connected ? "color:#43816b" : "color:#89959d");
        if (connected) sendState();
        logger->writeLog(connected ? "COM connected" : "COM disconnected", timer->snapshot());
    });
    connect(serial, &Serial::serialError, this, [this](const QString &message) {
        ui->statusbar->showMessage(message, 6000);
        logger->writeLog("UART error: " + message, timer->snapshot());
    });
    connect(serial, &Serial::activityTimedOut, this, [this] {
        ui->statusbar->showMessage("Нет входящих данных от МК более 3 секунд", 5000);
    });
    connect(serial, &Serial::dataRecivied, this, [this](const QByteArray &line) { ui->RX->setText("RX: " + QString::fromUtf8(line).left(90)); });
    connect(serial, &Serial::dataTransmitted, this, [this](const QByteArray &line) { ui->TX->setText("TX: " + QString::fromUtf8(line).left(90)); });
    connect(timer, &TimerEngine::stateChanged, this, &Interface::updateDisplay);
    connect(timer, &TimerEngine::commandExecuted, this, [this](const QString &event) { logger->writeLog(event, timer->snapshot()); });
    connect(timer, &TimerEngine::warning, this, [this](int seconds) {
        sendMessage({{"type", "warning"}, {"seconds_before_end", seconds}});
        logger->writeLog(QString("warning %1").arg(seconds), timer->snapshot());
        beep(2);
    });
    connect(timer, &TimerEngine::expired, this, [this] {
        sendMessage({{"type", "expired"}});
        logger->writeLog("expired", timer->snapshot());
        beep(3);
    });
    connect(logger, &Logs::logError, this, [this](const QString &error) { ui->statusbar->showMessage(error, 6000); });
    displayTimer.setInterval(100);
    connect(&displayTimer, &QTimer::timeout, this, &Interface::updateDisplay);
    displayTimer.start();
    transmitTimer.setInterval(500);
    connect(&transmitTimer, &QTimer::timeout, this, &Interface::sendState);
    transmitTimer.start();
    archiveTimer.setInterval(600000);
    connect(&archiveTimer, &QTimer::timeout, logger, &Logs::archiveNow);
    archiveTimer.start();
    auto shortcut = [this](const QKeySequence &keys, auto action) {
        auto *key = new QShortcut(keys, this);
        connect(key, &QShortcut::activated, this, [action] { if (!qobject_cast<QAbstractSpinBox *>(QApplication::focusWidget())) action(); });
    };
    shortcut(QKeySequence(Qt::Key_Space), [this] { on_StartPause_clicked(); });
    shortcut(QKeySequence(Qt::Key_Plus), [this] { on_Extend_clicked(); });
    shortcut(QKeySequence(Qt::Key_R), [this] { on_Reset_clicked(); });
    auto *fullscreenKey = new QShortcut(QKeySequence(Qt::Key_F11), this);
    connect(fullscreenKey, &QShortcut::activated, this, &Interface::on_Fullscreen_clicked);
    loadAvailablePorts();
    updateDisplay();
}
Interface::~Interface() { delete ui; }
void Interface::loadAvailablePorts() {
    const QString old = ui->COM->currentData().toString();
    ui->COM->clear();
    for (const auto &info : QSerialPortInfo::availablePorts()) {
        const QString label = info.description().isEmpty() ? info.portName() : info.portName() + " — " + info.description();
        ui->COM->addItem(label, info.portName());
    }
    const int previous = ui->COM->findData(old);
    if (previous >= 0) ui->COM->setCurrentIndex(previous);
}
void Interface::selectPort(const QString &name) {
    int index = ui->COM->findData(name);
    if (index < 0) { ui->COM->addItem(name, name); index = ui->COM->count()-1; }
    ui->COM->setCurrentIndex(index);
    emit sendCOM(name);
}
void Interface::on_COMbut_clicked() {
    if (serial->isOpen()) { serial->disconnectPort(); return; }
    const QString name = ui->COM->currentData().toString();
    if (name.isEmpty()) { ui->statusbar->showMessage("Выберите COM-порт после подключения платы", 5000); return; }
    emit sendCOM(name);
}
void Interface::on_COM_Refresh_clicked() { loadAvailablePorts(); }
void Interface::on_Auto_select_clicked() {
    loadAvailablePorts();
    for (const auto &info : QSerialPortInfo::availablePorts()) {
        if (info.description().contains("STM", Qt::CaseInsensitive) || (info.hasVendorIdentifier() && info.vendorIdentifier() == 0x0483)) {
            selectPort(info.portName()); return;
        }
    }
    ui->statusbar->showMessage("STM32 не найден автоматически. Выберите порт вручную.", 6000);
}
void Interface::sendMessage(const QJsonObject &message) {
    if (serial->isOpen()) serial->writeData(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)) + '\n');
}
void Interface::sendState() { sendMessage({{"type", "state"}, {"data", timer->snapshot()}}); }
void Interface::receiveLine(const QByteArray &line) {
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(line, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        sendMessage({{"type", "error"}, {"code", "invalid_json"}, {"detail", "expected JSON object"}}); return;
    }
    QString code, detail;
    if (timer->apply(document.object(), &code, &detail)) {
        sendState(); transmitTimer.start();
    } else sendMessage({{"type", "error"}, {"code", code}, {"detail", detail}});
}
void Interface::applyLocal(const QJsonObject &command) {
    QString code, detail;
    if (!timer->apply(command, &code, &detail)) ui->statusbar->showMessage("Команда недоступна в текущем состоянии", 4000);
    else { sendState(); transmitTimer.start(); }
}
void Interface::on_SetDuration_clicked() {
    const int seconds = ui->Minutes->value()*60 + ui->Seconds->value();
    if (seconds < 1 || seconds > TimerEngine::MaxSeconds) { ui->statusbar->showMessage("Длительность: от 1 секунды до 24 часов", 5000); return; }
    applyLocal({{"event", "set_duration"}, {"seconds", seconds}});
}
void Interface::on_StartPause_clicked() {
    const QString status = timer->snapshot().value("status").toString();
    if (status == "idle") { on_SetDuration_clicked(); if (timer->snapshot().value("status").toString() != "ready") return; }
    if (status == "expired") applyLocal({{"event", "reset"}});
    applyLocal({{"event", "start_pause"}});
}
void Interface::on_Extend_clicked() { applyLocal({{"event", "extend"}, {"seconds", 60}}); }
void Interface::on_Reset_clicked() { applyLocal({{"event", "reset"}}); }
void Interface::on_Logs_toggled(bool enabled) { logger->setLoggingState(enabled); }
void Interface::on_Open_Logs_clicked() { QDesktopServices::openUrl(QUrl::fromLocalFile(logger->directory())); }
void Interface::on_Fullscreen_clicked() {
    compact = !compact;
    ui->ComPanel->setVisible(!compact); ui->Controls->setVisible(!compact); ui->Diagnostics->setVisible(!compact); ui->statusbar->setVisible(!compact);
    ui->Fullscreen->setText(compact ? "Вернуться · F11" : "Экран для зала · F11");
    if (compact) showFullScreen(); else showNormal();
}
void Interface::beep(int count) {
    if (!ui->Sound->isChecked()) return;
    for (int i = 0; i < count; ++i) QTimer::singleShot(i*350, this, [] { QApplication::beep(); });
}
void Interface::updateDisplay() {
    const QJsonObject state = timer->snapshot();
    const QString status = state.value("status").toString();
    const QString phase = state.value("phase").toString();
    const qint64 ms = state.value("remaining_ms").toInteger();
    const qint64 sec = (qAbs(ms) + 999)/1000;
    const QString text = (ms < 0 ? QString::fromUtf8("−") : QString()) + QString("%1:%2").arg(sec/60, 2, 10, QLatin1Char('0')).arg(sec%60, 2, 10, QLatin1Char('0'));
    ui->TimerDisplay->setText(text);
    QFont font = ui->TimerDisplay->font();
    font.setPixelSize(qBound(48, int(ui->TimerDisplay->width() / (qMax(5,int(text.size()))*0.65)), 260));
    ui->TimerDisplay->setFont(font);
    QString color = "#1c292f";
    if (status == "idle" || status == "paused") color = "#a4afb6";
    else if (status == "ready") color = "#397e94";
    else if (phase == "under_five_minutes") color = "#aa8617";
    else if (phase == "last_minute") color = "#d06528";
    else if (phase == "overtime") color = "#cc3e42";
    ui->TimerDisplay->setStyleSheet("color:" + color + "; font-weight:600;");
    const QMap<QString, QString> labels{{"waiting","Ожидание"},{"ready","Готов к запуску"},{"running","Идёт выступление"},{"paused","Пауза"},{"under_five_minutes","Меньше 5 минут"},{"last_minute","Последняя минута"},{"overtime","Время вышло"}};
    ui->TimerStatus->setText(labels.value(phase));
    ui->StartPause->setText(status == "running" ? "Пауза" : status == "paused" ? "Продолжить" : status == "expired" ? "Заново" : "Начать");
    ui->Extend->setEnabled(status == "running" || status == "paused" || status == "expired");
    ui->Reset->setEnabled(status != "idle");
    const qint64 duration = state.value("duration_ms").toInteger();
    ui->Progress->setValue(duration > 0 ? int(qBound(qint64(0), ms*1000/duration, qint64(1000))) : 0);
}
