QT += core gui widgets testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = tst_publickeymanager

INCLUDEPATH += ../../src/publickeymanager

SOURCES += \
    publickeymanager_test.cpp \
    ../../src/publickeymanager/publickeymanager.cpp

HEADERS += ../../src/publickeymanager/publickeymanager.h
FORMS += ../../src/publickeymanager/publickeymanager.ui
