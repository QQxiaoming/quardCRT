QT += core testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = tst_scriptkeymap

INCLUDEPATH += ../../src/scriptengine

SOURCES += \
    scriptkeymap_test.cpp \
    ../../src/scriptengine/scriptkeymap.cpp

HEADERS += \
    ../../src/scriptengine/scriptkeymap.h
