QT += core testlib xml
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = tst_translations

DEFINES += TRANSLATIONS_SOURCE_DIR=\\\"$$PWD/../..\\\"

SOURCES += translations_test.cpp
