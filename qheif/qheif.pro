TEMPLATE = lib
TARGET = qheif
CONFIG += plugin c++17
QT = core gui
DESTDIR = ../bin/imageformats
SOURCES = qheif.cpp
DISTFILES = heif.json

include(libheif.pri)
!qv_heif: error("Missing libheif development files. See HowToBuild.md.")
win32 {
    INCLUDEPATH += $$HEIF_ROOT/include
    LIBS += $$HEIF_ROOT/lib/heif.lib
    runtime.files = $$HEIF_RUNTIME
    runtime.path = ../bin
    licenses.files = $$HEIF_LICENSES
    licenses.path = ../bin/licenses/libheif
    COPIES += runtime licenses
} else {
    CONFIG += link_pkgconfig
    PKGCONFIG += libheif
}
