# Keep the viewer buildable without the optional HEIF SDK.
win32-msvc*:equals(QT_ARCH, x86_64) {
    isEmpty(HEIF_ROOT): HEIF_ROOT = $$PWD/../build/deps/libheif
    exists($$HEIF_ROOT/heif.lib) {
        CONFIG += qv_heif
        HEIF_LIBS = heif libde265 dav1d aom libsharpyuv
        for(name, HEIF_LIBS) {
            HEIF_RUNTIME += $$HEIF_ROOT/bin/$${name}.dll
        }
        HEIF_LICENSES = $$files($$HEIF_ROOT/licenses/*)
    }
}
unix:packagesExist("libheif >= 1.23.7"): CONFIG += qv_heif
