# Everything but main.cpp, shared by the app and its tests.
INCLUDEPATH += $$PWD/src
HEADERS += $$files($$PWD/src/*.h)
SOURCES += $$files($$PWD/src/*.cpp)
SOURCES -= $$PWD/src/main.cpp

# Compiled into the binary: the window, its translations, the agent skill.
resources.files = $$files($$PWD/src/*.qml) $$files($$PWD/src/i18n/*.json) $$files($$PWD/src/skill/*) $$PWD/src/quiet.sh $$PWD/src/shelf.csv
resources.base = $$PWD/src
resources.prefix = /
RESOURCES += resources
