QT += core gui widgets serialport testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = tst_quickconnectwindow

DEFINES += QUICKCONNECT_TEST_FONT_PATH=\\\"$$PWD/../../icons/fontawesome-webfont-v6.6.0-solid-900.ttf\\\"

INCLUDEPATH += \
    ../../lib/QFontIcon \
    ../../src/quickconnectwindow \
    ../../src/util

SOURCES += \
    quickconnectwindow_test.cpp \
    ../../lib/QFontIcon/qfonticon.cpp \
    ../../src/quickconnectwindow/quickconnectwindow.cpp

HEADERS += \
    ../../lib/QFontIcon/qfonticon.h \
    ../../src/quickconnectwindow/quickconnectwindow.h \
    ../../src/util/passwordedit.h

FORMS += \
    ../../src/quickconnectwindow/quickconnectwindow.ui
