QT += core gui qml quick quickcontrols2 webenginequick network sql concurrent dbus

LIBS += -lcrypto

CONFIG += c++17 release
TARGET = nodaysidle-browser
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
    src/launch.cpp \
    src/notifier.cpp \
    src/session.cpp \
    src/windows.cpp

RESOURCES += src/resources.qrc
