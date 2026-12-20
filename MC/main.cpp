#include "interface.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QCoreApplication::setOrganizationName("ISHITR");
    QCoreApplication::setApplicationName("SpeechTimer");
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({"port", "Connect to a COM/UART port at 9600 baud", "name"});
    parser.process(a);
    Interface w;
    if (parser.isSet("port")) QTimer::singleShot(0, &w, [&w, &parser] { w.selectPort(parser.value("port")); });
    w.show();

    return a.exec();
}
