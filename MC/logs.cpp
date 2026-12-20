#include "logs.h"
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QStandardPaths>
Logs::Logs(QObject *parent) : QObject(parent) {
    m_directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/logs";
    QDir().mkpath(m_directory);
    logFile.setFileName(m_directory + "/timer.jsonl");
}
void Logs::setLoggingState(bool enabled) {
    isLogging = enabled;
    if (!enabled) { logFile.close(); return; }
    if (!logFile.isOpen() && !logFile.open(QIODevice::WriteOnly | QIODevice::Append)) {
        isLogging = false;
        emit logError("Не удалось открыть журнал: " + logFile.errorString());
    }
}
void Logs::writeLog(const QString &event, const QJsonObject &state) {
    if (!isLogging || !logFile.isOpen()) return;
    const QJsonObject record{{"time", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}, {"event", event}, {"state", state}};
    logFile.write(QJsonDocument(record).toJson(QJsonDocument::Compact) + '\n');
    logFile.flush();
}
void Logs::archiveNow() {
    if (!logFile.exists() || logFile.size() == 0) return;
    logFile.close();
    const QString archive = m_directory + "/timer_" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd_HHmmss_zzz") + ".jsonl";
    if (!logFile.rename(archive)) emit logError("Не удалось архивировать журнал");
    logFile.setFileName(m_directory + "/timer.jsonl");
    if (isLogging) setLoggingState(true);
}
