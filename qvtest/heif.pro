QT = core gui testlib
TEMPLATE = app
TARGET = tst_heif
CONFIG += testcase console
CONFIG -= app_bundle
SOURCES = tst_heif.cpp
DEFINES += HEIF_SAMPLES=\\\"$$PWD/../build/heif-samples/\\\"
