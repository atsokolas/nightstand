QT += core gui concurrent dbus network sql pdf qml quick quickcontrols2 webenginequick

CONFIG += c++17 release
TARGET = nightstand
TEMPLATE = app

include(sources.pri)
SOURCES += src/main.cpp
