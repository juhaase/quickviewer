include("QVproject.pri")

TEMPLATE = subdirs
SUBDIRS = \
    ResizeHalf \
    easyexif \
    fileloader \
    zimg \
    qsvgrenderer \
    QuickViewer \

#   qvtest


QuickViewer.depends = ResizeHalf easyexif fileloader zimg qsvgrenderer
qvtest.depends = fileloader

!qv_without_jxl {
    include(qjxl/libjxl.pri)
    SUBDIRS += qjxl
    QuickViewer.depends += qjxl
}

!qv_without_heif {
    include(qheif/libheif.pri)
    SUBDIRS += qheif
    QuickViewer.depends += qheif
}

contains(DEFINES, QV_WITH_LUMINOR) {
    SUBDIRS += luminor
    QuickViewer.depends += luminor
}

win32 {
    SUBDIRS += AssociateFilesWithQuickViewer
}

CODECFORSRC = UTF-8

TRANSLATIONS = \
    QuickViewer/translations/quickviewer_en.ts \
    QuickViewer/translations/quickviewer_ja.ts \
    QuickViewer/translations/quickviewer_es.ts \
    QuickViewer/translations/quickviewer_zh.ts \
    QuickViewer/translations/quickviewer_el.ts \
    QuickViewer/translations/quickviewer_fr.ts \
    QuickViewer/translations/quickviewer_ru.ts \
    QuickViewer/translations/quickviewer_ar.ts \

DISTFILES += \
    QuickViewer/translations/quickviewer_ja.qm \
