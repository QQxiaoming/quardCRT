QT += core gui widgets network testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = tst_sftpwindow

include(../../lib/QFontIcon/QFontIcon.pri)
include(../../lib/qcustomfilesystemmodel/qcustomfilesystemmodel.pri)
include(../../lib/qtssh/qtssh.pri)

INCLUDEPATH += ../../src/sftpwindow ../../src/util

SOURCES += \
    sftpwindow_test.cpp \
    ../../src/sftpwindow/sftpwindow.cpp \
    ../../src/sftpwindow/sftpmenubookmarkwidget.cpp \
    ../../src/util/globalsetting.cpp

HEADERS += \
    ../../src/sftpwindow/sftpwindow.h \
    ../../src/sftpwindow/sftpmenubookmarkwidget.h \
    ../../src/util/globalsetting.h

FORMS += \
    ../../src/sftpwindow/sftpwindow.ui \
    ../../src/sftpwindow/sftpmenubookmarkwidget.ui
