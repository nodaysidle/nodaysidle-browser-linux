# Window-less checks of the browser's core, run by scripts/validate.sh.
# Uses only modules the app already links; no test framework.
QT += core gui qml network sql webenginecore webenginequick concurrent dbus
LIBS += -lcrypto
CONFIG += c++17 console
CONFIG -= app_bundle
TARGET = nds-checks
TEMPLATE = app

ROOT = $$PWD/..
INCLUDEPATH += $$ROOT/src
DEFINES += NDS_TESTS_DIR=\\\"$$PWD\\\"

HEADERS += $$ROOT/src/backend.h $$ROOT/src/theme.h $$ROOT/src/adblock.h $$ROOT/src/adfilter.h $$ROOT/src/listupdater.h $$ROOT/src/prefs.h $$ROOT/src/sitedata.h $$ROOT/src/vault.h $$ROOT/src/importer.h $$ROOT/src/handoff.h $$ROOT/src/launch.h $$ROOT/src/notifier.h $$ROOT/src/session.h
SOURCES += checks.cpp $$ROOT/src/backend.cpp $$ROOT/src/theme.cpp $$ROOT/src/adblock.cpp $$ROOT/src/adfilter.cpp $$ROOT/src/listupdater.cpp $$ROOT/src/prefs.cpp $$ROOT/src/sitedata.cpp $$ROOT/src/vault.cpp $$ROOT/src/importer.cpp $$ROOT/src/handoff.cpp $$ROOT/src/launch.cpp $$ROOT/src/notifier.cpp $$ROOT/src/session.cpp
RESOURCES += $$ROOT/src/resources.qrc
