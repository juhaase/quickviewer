# Shared by the file loader, the viewer and the loader tests.
win32 {
    ARCHIVE_SDK = $$clean_path($$PWD/../build/deps/libarchive/x64-windows)
    !exists($$ARCHIVE_SDK/include/archive.h)|!exists($$ARCHIVE_SDK/include/unarr.h) {
        error("Build the archive reader with scripts/install-libarchive.ps1 first")
    }
    INCLUDEPATH += $$ARCHIVE_SDK/include
    DEFINES += UNARR_IS_SHARED_LIBRARY
    ARCHIVE_RUNTIME = $$ARCHIVE_SDK/bin/archive.dll $$ARCHIVE_SDK/bin/unarr.dll
    ARCHIVE_LICENSES = $$files($$ARCHIVE_SDK/licenses/*.txt)
    !equals(TEMPLATE, lib) {
        LIBS += -L$$ARCHIVE_SDK/lib -larchive -lunarr
        PRE_TARGETDEPS += $$ARCHIVE_SDK/lib/archive.lib $$ARCHIVE_SDK/lib/unarr.lib
    }
} else {
    CONFIG += link_pkgconfig
    PKGCONFIG += libarchive libunarr
}
