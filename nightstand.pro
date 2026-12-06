QT += core gui concurrent dbus network sql pdf qml quick quickcontrols2 webenginequick

CONFIG += c++17 release
TARGET = nightstand
TEMPLATE = app

include(sources.pri)
SOURCES += src/main.cpp

# The version lives once, in the PKGBUILD.
DEFINES += APP_VERSION=\\\"$$system(sed -n 's/^pkgver=//p' $$PWD/pkgbuild/PKGBUILD)\\\"
