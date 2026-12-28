#-------------------------------------------------
#
# Project created by QtCreator 2014-02-08T18:57:16
#
#-------------------------------------------------

QT       -= core

TARGET = easyexif
TEMPLATE = lib
CONFIG += staticlib

*g++* {
    QMAKE_CXXFLAGS += -std=c++11
}

# Build the signed EXIF fields from a patched copy. Limit Git to this
# build directory even when the shadow build sits inside the checkout.
EXIF_SOURCE = $$PWD/easyexif/exif.cpp
EXIF_PATCH = $$PWD/signed-rationals.patch
signed_exif.input = EXIF_SOURCE
signed_exif.depends = $$EXIF_PATCH
signed_exif.output = exif-signed.cpp
signed_exif.commands = $(COPY_FILE) ${QMAKE_FILE_IN} exif-signed.tmp && \
    git --git-dir=. --work-tree=. apply --no-index --ignore-space-change $$shell_quote($$shell_path($$EXIF_PATCH)) && \
    $(COPY_FILE) exif-signed.tmp ${QMAKE_FILE_OUT}
signed_exif.variable_out = SOURCES
QMAKE_EXTRA_COMPILERS += signed_exif
QMAKE_CLEAN += exif-signed.tmp

HEADERS += \
    $$PWD/easyexif/exif.h

INCLUDEPATH += \
    $$PWD/easyexif

DESTDIR = ../lib
