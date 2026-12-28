# Keep the viewer buildable without the optional HEIF SDK.
win32-msvc*:equals(QT_ARCH, x86_64) {
    isEmpty(HEIF_ROOT): HEIF_ROOT = $$PWD/../build/deps/libheif
    exists($$HEIF_ROOT/lib/heif.lib) {
        CONFIG += qv_heif
        HEIF_DLLS = $$cat($$PWD/runtime.txt, lines)
        for(dll, HEIF_DLLS) {
            HEIF_RUNTIME += $$HEIF_ROOT/bin/$$dll
        }
        HEIF_LICENSES = $$files($$HEIF_ROOT/licenses/*)
    }
}
unix:packagesExist("libheif >= 1.23.7"): CONFIG += qv_heif
