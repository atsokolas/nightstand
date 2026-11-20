QT += core gui concurrent dbus network sql pdf qml quick quickcontrols2 testlib
CONFIG += c++17 testcase
TARGET = nightstand_tests
TEMPLATE = app

include(../sources.pri)
SOURCES += nightstand_tests.cpp
