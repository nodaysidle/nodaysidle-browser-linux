# Keyboard and mouse tests of the browser's QML components, run by scripts/validate.sh.
# Test-only: QtQuickTest ships with qt6-declarative, which the app already needs.
QT += quick qmltest
CONFIG += c++17 warn_on
CONFIG -= app_bundle
TARGET = nds-qmltests
TEMPLATE = app

ROOT = $$PWD/../..
INCLUDEPATH += $$ROOT/src
DEFINES += QUICK_TEST_SOURCE_DIR=\\\"$$PWD\\\" NDS_TESTS_DIR=\\\"$$PWD/..\\\"

HEADERS += $$ROOT/src/theme.h
SOURCES += main.cpp $$ROOT/src/theme.cpp
