#ifndef SERIAL_H
#define SERIAL_H
#include <QObject>
#include <QSerialPort>
#include <QTimer>

class Serial : public QObject {
    Q_OBJECT
public:
    explicit Serial(QObject *parent = nullptr);
    bool isOpen() const { return port->isOpen(); }
    void writeCOM(QString name);
    void writeBitrate(QString value);
    bool writeData(QString data);
    void disconnectPort();
    void consume(const QByteArray &data);
    static constexpr int BaudRate = 9600;
signals:
    void lineReceived(QByteArray line);
    void connectionStatusChanged(bool connected);
    void dataRecivied(QByteArray line);
    void dataTransmitted(QByteArray line);
    void serialError(QString detail);
    void activityTimedOut();
private slots:
    void readData();
private:
    void openRequestedPort();
    QSerialPort *port;
    QByteArray buffer;
    bool dropping = false;
    bool requested = false;
    bool opening = false;
    QString requestedPort;
    QString lastError;
    QTimer watchdogTimer;
    QTimer reconnectTimer;
};
#endif
