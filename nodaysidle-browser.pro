QT += core gui qml quick quickcontrols2 webenginequick network sql concurrent dbus

LIBS += -lcrypto

CONFIG += c++17 release
# The app; nodaysidle-browser is the launcher in front of it (below).
TARGET = nodaysidle-browser-app
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/theme.h \
    src/adblock.h \
    src/adfilter.h \
    src/listupdater.h \
    src/prefs.h \
    src/sitedata.h \
    src/vault.h \
    src/importer.h \
    src/handoff.h \
    src/launch.h \
    src/notifier.h \
    src/session.h \
    src/windows.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/adblock.cpp \
    src/adfilter.cpp \
    src/listupdater.cpp \
    src/prefs.cpp \
    src/sitedata.cpp \
    src/theme.cpp \
    src/vault.cpp \
    src/importer.cpp \
    src/handoff.cpp \
    src/launch.cpp \
    src/notifier.cpp \
    src/session.cpp \
    src/windows.cpp

RESOURCES += src/resources.qrc

# The nodaysidle-browser command: C++ and libc only, no Qt, so a second launch hands its
# addresses to the running window in a few milliseconds instead of loading QtWebEngine first.
# It runs nodaysidle-browser-app in its own process for everything else.
launcher.target = nodaysidle-browser
launcher.depends = $$PWD/src/launcher.cpp $$PWD/src/handoff.cpp $$PWD/src/handoff.h
launcher.commands = $(CXX) -std=c++17 $$QMAKE_CXXFLAGS_RELEASE $$QMAKE_CXXFLAGS -Wall -Wextra -o $$launcher.target \
    $$PWD/src/launcher.cpp $$PWD/src/handoff.cpp $$QMAKE_LFLAGS
QMAKE_EXTRA_TARGETS += launcher
PRE_TARGETDEPS += nodaysidle-browser
QMAKE_CLEAN += nodaysidle-browser
