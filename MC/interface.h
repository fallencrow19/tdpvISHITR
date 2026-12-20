#ifndef INTERFACE_H
#define INTERFACE_H
#include <QMainWindow>
#include <QJsonObject>
#include <QTimer>
#include "serial.h"
#include "logs.h"
#include "timerengine.h"
QT_BEGIN_NAMESPACE
namespace Ui { class Interface; }
QT_END_NAMESPACE
class Interface : public QMainWindow {
    Q_OBJECT
public:
    explicit Interface(QWidget *parent = nullptr);
    ~Interface();
    void selectPort(const QString &portName);
signals:
    void sendCOM(QString com);
    void sendBitrate(QString bitrate);
private slots:
    void loadAvailablePorts();
    void on_COMbut_clicked();
    void on_COM_Refresh_clicked();
    void on_Auto_select_clicked();
    void on_SetDuration_clicked();
    void on_StartPause_clicked();
    void on_Extend_clicked();
    void on_Reset_clicked();
    void on_Logs_toggled(bool enabled);
    void on_Open_Logs_clicked();
    void on_Fullscreen_clicked();
    void receiveLine(const QByteArray &line);
    void updateDisplay();
private:
    void applyLocal(const QJsonObject &command);
    void sendMessage(const QJsonObject &message);
    void sendState();
    void beep(int count);
    Ui::Interface *ui;
    Serial *serial;
    Logs *logger;
    TimerEngine *timer;
    QTimer displayTimer;
    QTimer transmitTimer;
    QTimer archiveTimer;
    bool compact = false;
};
#endif
