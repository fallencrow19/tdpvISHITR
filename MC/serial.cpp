#include "serial.h"

Serial::Serial(QObject *parent) : QObject(parent), port(new QSerialPort(this)) {
    // Connect once; reopening a COM port must not duplicate readyRead handlers.
    connect(port, &QSerialPort::readyRead, this, &Serial::readData);
    connect(port, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError error) {
        if (error != QSerialPort::ResourceError || opening) return;
        watchdogTimer.stop();
        port->close();
        buffer.clear(); dropping = false;
        emit connectionStatusChanged(false);
        emit serialError(port->errorString());
    });
    watchdogTimer.setSingleShot(true);
    watchdogTimer.setInterval(3000);
    connect(&watchdogTimer, &QTimer::timeout, this, &Serial::activityTimedOut);
    reconnectTimer.setInterval(1000);
    connect(&reconnectTimer, &QTimer::timeout, this, [this] { if (requested && !port->isOpen()) openRequestedPort(); });
    reconnectTimer.start();
}
void Serial::writeCOM(QString name) {
    disconnectPort();
    if (name.trimmed().isEmpty()) { emit serialError("Выберите COM-порт"); return; }
    requestedPort = name.trimmed(); requested = true;
    openRequestedPort();
}
void Serial::disconnectPort() {
    requested = false; watchdogTimer.stop(); port->close(); buffer.clear(); dropping = false;
    emit connectionStatusChanged(false);
}
void Serial::openRequestedPort() {
    port->setPortName(requestedPort);
    port->setBaudRate(BaudRate);
    port->setDataBits(QSerialPort::Data8);
    port->setParity(QSerialPort::NoParity);
    port->setStopBits(QSerialPort::OneStop);
    port->setFlowControl(QSerialPort::NoFlowControl);
    opening = true;
    const bool success = port->open(QIODevice::ReadWrite);
    opening = false;
    if (success) {
        lastError.clear(); watchdogTimer.start();
        emit connectionStatusChanged(true);
    } else if (lastError != port->errorString()) {
        lastError = port->errorString();
        emit serialError(lastError);
    }
}
void Serial::writeBitrate(QString value) {
    if (value != "9600") emit serialError("Для таймера используется только 9600 бод, 8N1");
}
bool Serial::writeData(QString data) {
    if (!port->isOpen()) return false;
    if (port->bytesToWrite() > 2048) { emit serialError("Буфер UART занят: уменьшите частоту команд"); return false; }
    const QByteArray bytes = data.toUtf8();
    if (port->write(bytes) != bytes.size()) { emit serialError(port->errorString()); return false; }
    emit dataTransmitted(bytes.trimmed());
    return true;
}
void Serial::readData() { consume(port->readAll()); }
void Serial::consume(const QByteArray &data) {
    for (char byte : data) {
        if (byte == '\n') {
            if (dropping) dropping = false;
            else if (!buffer.trimmed().isEmpty()) {
                const QByteArray line = buffer.trimmed();
                watchdogTimer.start();
                emit dataRecivied(line);
                emit lineReceived(line);
            }
            buffer.clear();
        } else if (!dropping) {
            buffer.append(byte);
            if (buffer.size() > 512) {
                buffer.clear(); dropping = true;
                emit serialError("Входящая строка UART длиннее 512 байт");
                writeData("{\"type\":\"error\",\"code\":\"frame_too_long\",\"detail\":\"maximum frame length is 512 bytes\"}\n");
            }
        }
    }
}
