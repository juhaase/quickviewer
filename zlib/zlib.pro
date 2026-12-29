# Standalone legacy target. The reader SDK and Deflate64 adapter use the submodule directly.
TARGET = zlib
TEMPLATE = lib
CONFIG -= qt
CONFIG += staticlib
DESTDIR = ../lib

INCLUDEPATH += $$PWD/zlib
unix: DEFINES += HAVE_UNISTD_H
msvc: DEFINES += _CRT_SECURE_NO_DEPRECATE _CRT_NONSTDC_NO_DEPRECATE

# zlib 1.4 provides a portable implementation for all 15 library units.
SOURCES += $$files($$PWD/zlib/*.c)
HEADERS += $$files($$PWD/zlib/*.h)
