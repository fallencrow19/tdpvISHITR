#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include "timerengine.h"
#include "serial.h"

class TimerTests : public QObject {
    Q_OBJECT
private slots:
    void lifecycle() {
        qint64 now = 1700000000000;
        TimerEngine timer(nullptr, [&] { return now; });
        QVERIFY(timer.apply({{"event","set_duration"},{"seconds",900}}));
        QCOMPARE(timer.snapshot()["status"].toString(), "ready");
        QVERIFY(timer.apply({{"event","start_pause"}}));
        now += 1234;
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(), 898766);
        QVERIFY(timer.apply({{"event","start_pause"}}));
        now += 20000;
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(), 898766);
        QCOMPARE(timer.snapshot()["status"].toString(), "paused");
        QVERIFY(timer.apply({{"event","extend"}}));
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(), 958766);
        QVERIFY(timer.apply({{"event","resume"}}));
        QCOMPARE(timer.snapshot()["status"].toString(), "running");
        QVERIFY(timer.apply({{"event","reset"}}));
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(), 900000);
        QCOMPARE(timer.snapshot()["status"].toString(), "ready");
    }
    void warningsAndOvertime() {
        qint64 now = 1700000000000;
        TimerEngine timer(nullptr, [&] { return now; });
        QSignalSpy warnings(&timer, &TimerEngine::warning);
        QSignalSpy expired(&timer, &TimerEngine::expired);
        QVERIFY(timer.apply({{"event","set_duration"},{"seconds",900}}));
        QVERIFY(timer.apply({{"event","start"}}));
        now += 600000; timer.tick();
        QCOMPARE(warnings.count(),1);
        QCOMPARE(warnings[0][0].toInt(),300);
        timer.tick(); QCOMPARE(warnings.count(),1);
        now += 180000; timer.tick();
        QCOMPARE(warnings[1][0].toInt(),120);
        now += 60000; timer.tick();
        QCOMPARE(warnings[2][0].toInt(),60);
        now += 60001; timer.tick();
        QCOMPARE(expired.count(),1);
        QCOMPARE(timer.snapshot()["status"].toString(),"expired");
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),-1);
        now += 19999;
        QVERIFY(timer.apply({{"event","extend"},{"seconds",60}}));
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),40000);
        QCOMPARE(timer.snapshot()["status"].toString(),"running");
    }
    void extendRearmsWarning() {
        qint64 now = 1700000000000;
        TimerEngine timer(nullptr, [&] { return now; });
        QSignalSpy warnings(&timer, &TimerEngine::warning);
        QVERIFY(timer.apply({{"event","set_duration"},{"seconds",600}}));
        QVERIFY(timer.apply({{"event","start"}}));
        now += 300000; timer.tick();
        QVERIFY(timer.apply({{"event","extend"},{"seconds",60}}));
        now += 60000; timer.tick();
        QCOMPARE(warnings.count(),2);
        QCOMPARE(warnings[1][0].toInt(),300);
    }
    void rejectInvalidCommands() {
        TimerEngine timer;
        QString code;
        QVERIFY(!timer.apply({{"event","start"}}, &code));
        QCOMPARE(code,"invalid_state");
        for (auto value : {QJsonValue(0), QJsonValue(86401), QJsonValue(true), QJsonValue("60"), QJsonValue(1.5)}) {
            QVERIFY(!timer.apply({{"event","set_duration"},{"seconds",value}},&code));
            QCOMPARE(code,"invalid_seconds");
        }
        QVERIFY(!timer.apply({{"event","unknown"}},&code));
        QCOMPARE(code,"invalid_command");
        QVERIFY(!timer.apply({{"event","reset"},{"extra",1}},&code));
        QCOMPARE(code,"invalid_command");
        QCOMPARE(timer.snapshot()["status"].toString(),"idle");
        QCOMPARE(timer.snapshot()["version"].toInteger(),0);
    }
    void persistence() {
        QTemporaryDir directory;
        const QString file=directory.filePath("state.ini");
        qint64 now = 1700000000000;
        {
            TimerEngine timer(nullptr,[&]{return now;},file);
            QVERIFY(timer.apply({{"event","set_duration"},{"seconds",600}}));
            QVERIFY(timer.apply({{"event","start"}}));
        }
        now += 100000;
        {
            TimerEngine timer(nullptr,[&]{return now;},file);
            QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),500000);
            QVERIFY(timer.apply({{"event","pause"}}));
        }
        now += 200000;
        TimerEngine timer(nullptr,[&]{return now;},file);
        QCOMPARE(timer.snapshot()["status"].toString(),"paused");
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),500000);
    }
    void serialFraming() {
        Serial serial;
        QSignalSpy lines(&serial,&Serial::lineReceived);
        QSignalSpy errors(&serial,&Serial::serialError);
        serial.consume("{\"event\":\"sta");
        QCOMPARE(lines.count(),0);
        serial.consume("rt_pause\"}\r\n{\"event\":\"reset\"}\n");
        QCOMPARE(lines.count(),2);
        QCOMPARE(lines[0][0].toByteArray(),QByteArray("{\"event\":\"start_pause\"}"));
        serial.consume(QByteArray(513,'x') + "\n{\"event\":\"get_state\"}\n");
        QCOMPARE(errors.count(),1);
        QCOMPARE(lines.count(),3);
    }
    void wireBudget() {
        TimerEngine timer;
        QVERIFY(timer.apply({{"event","set_duration"},{"seconds",86400}}));
        const QByteArray frame=QJsonDocument(QJsonObject{{"type","state"},{"data",timer.snapshot()}}).toJson(QJsonDocument::Compact)+'\n';
        QVERIFY(frame.size()*2*10 < Serial::BaudRate*0.8);
    }
};
QTEST_GUILESS_MAIN(TimerTests)
#include "timer_tests.moc"
