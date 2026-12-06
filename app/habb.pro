# habb: Home Assistant for BlackBerry 10 (Cascades).
# Shared object loaded by the launcher's /bin/cascades (Tengram's pattern).
# gcc 4.6.3 (the NDK default), C++98, Qt 4.8.
TEMPLATE = lib
TARGET = habb
CONFIG += qt warn_on release plugin
QT += declarative network gui
LIBS += -lbbcascades -lbbdata -lbps -lscreen
QMAKE_CXXFLAGS += -Wno-psabi

SOURCES += src/main.cpp src/habb.cpp src/dashboard.cpp src/haws.cpp src/settings.cpp src/haapi.cpp
HEADERS += src/habb.h src/dashboard.h src/haws.h src/settings.h src/haapi.h

DESTDIR = app
OBJECTS_DIR = obj
MOC_DIR = moc

CODECFORTR = UTF-8
CODECFORSRC = UTF-8
