QT += core gui widgets serialport
CONFIG += c++17
TARGET = SpeechTimer
SOURCES += main.cpp interface.cpp serial.cpp logs.cpp timerengine.cpp
HEADERS += interface.h serial.h logs.h timerengine.h v.h
FORMS += interface.ui
RESOURCES += res.qrc
