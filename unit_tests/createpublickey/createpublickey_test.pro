QT += core gui widgets testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = tst_createpublickey

INCLUDEPATH += \
    ../../src/createpublickeywindow \
    ../../src/publickeymanager

SOURCES += \
    createpublickey_test.cpp \
    ../../src/createpublickeywindow/rsakeygenerator.cpp \
    ../../src/createpublickeywindow/createpublickey.cpp

HEADERS += \
    ../../src/createpublickeywindow/createpublickey.h \
    ../../src/createpublickeywindow/rsakeygenerator.h

FORMS += ../../src/createpublickeywindow/createpublickey.ui

isEmpty(LIBSSH2_DIR): LIBSSH2_DIR = /libssh2
INCLUDEPATH += $${LIBSSH2_DIR}/include
win32-msvc*: LIBS += $${LIBSSH2_DIR}/lib/libcrypto.lib
else: LIBS += -L$${LIBSSH2_DIR}/lib -lcrypto
win32: LIBS += -ladvapi32
