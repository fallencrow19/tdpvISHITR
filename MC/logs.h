#ifndef LOGS_H
#define LOGS_H
#include <QObject>
#include <QFile>
#include <QJsonObject>
class Logs : public QObject {
    Q_OBJECT
public:
    explicit Logs(QObject *parent = nullptr);
    QString directory() const { return m_directory; }
public slots:
    void writeLog(const QString &event, const QJsonObject &state = {});
    void setLoggingState(bool enabled);
    void archiveNow();
signals:
    void logError(QString message);
private:
    QFile logFile;
    bool isLogging = false;
    QString m_directory;
};
#endif
