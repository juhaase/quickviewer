#-------------------------------------------------
#
# Project created by QtCreator 2014-02-08T18:57:16
#
#-------------------------------------------------

QT       += core gui concurrent

TARGET = fileloader
TEMPLATE = lib

win32-msvc* {
    CONFIG += staticlib
    QMAKE_CXXFLAGS += /wd4819
}

*clang* || *g++* {
    CONFIG += c++17
    win32: CONFIG += staticlib
    QMAKE_LFLAGS += -Wl,-rpath,../lib
    DEFINES += NTDDI_VERSION=NTDDI_VISTA
}

win32 {
    LIBS += -luser32 -ladvapi32 -lShlwapi -loleaut32 -lole32
}
unix {
    DEFINES += _UNIX
}
include(archive.pri)
INCLUDEPATH += $$PWD/../zlib/zlib
SOURCES += \
    $$PWD/fileloader.cpp \
    $$PWD/fileloaderarchive.cpp \
    $$PWD/fileloaderdirectory.cpp \
    $$PWD/fileloadersubdirectory.cpp \
    $$PWD/../zlib/zlib/contrib/infback9/infback9.c \
    $$PWD/../zlib/zlib/contrib/infback9/inftree9.c \
    $$PWD/../zlib/zlib/zutil.c

HEADERS += \
    $$PWD/fileloader.h \
    $$PWD/fileloaderarchive.h \
    $$PWD/fileloaderdirectory.h \
    $$PWD/fileloadersubdirectory.h

DESTDIR = ../lib
