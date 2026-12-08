QT += core network testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = tst_qtssh_integration
include(../../lib/qtssh/qtssh.pri)
SOURCES += qtssh_integration_test.cpp
