TEMPLATE = lib
TARGET = qjxl
CONFIG += plugin c++17
QT = core gui
DESTDIR = ../bin/imageformats
SOURCES = qjxl.cpp
DISTFILES = jxl.json

include(libjxl.pri)
!qv_jxl: error("Missing libjxl development files. See HowToBuild.md.")
win32 {
    INCLUDEPATH += $$JXL_ROOT/include
    LIBS += -L$$JXL_ROOT/lib -ljxl -ljxl_cms
    runtime.files = $$JXL_RUNTIME
    runtime.path = ../bin
    licenses.files = $$JXL_LICENSES
    licenses.path = ../bin/licenses/libjxl
    COPIES += runtime licenses
} else {
    CONFIG += link_pkgconfig
    PKGCONFIG += libjxl libjxl_cms
}
