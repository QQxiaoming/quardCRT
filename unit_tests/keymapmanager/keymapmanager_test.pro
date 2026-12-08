QT += core gui widgets testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = tst_keymapmanager

INCLUDEPATH += \
    ../../lib/qtermwidget/util \
    ../../src/keymapmanager \
    ../../src/util

SOURCES += \
    keymapmanager_test.cpp \
    ../../lib/qtermwidget/util/KeyboardTranslator.cpp \
    ../../src/keymapmanager/keymapmanager.cpp \
    ../../src/util/globalsetting.cpp

HEADERS += \
    ../../lib/qtermwidget/util/KeyboardTranslator.h \
    ../../src/keymapmanager/keymapmanager.h \
    ../../src/util/globalsetting.h

FORMS += ../../src/keymapmanager/keymapmanager.ui
RESOURCES += ../../lib/qtermwidget/res.qrc
