# Standalone legacy target. QuickViewer uses Qt7z for ZIP files.
QT = core
TARGET = quazip
TEMPLATE = lib
CONFIG += staticlib c++17
DEFINES += QUAZIP_STATIC
DESTDIR = ../lib

src = $$PWD/quazip/quazip
INCLUDEPATH += $$PWD $$src $$PWD/../zlib/zlib
SOURCES += $$files($$src/*.cpp) $$files($$src/*.c)
HEADERS += $$files($$src/*.h) quazip_config.h
