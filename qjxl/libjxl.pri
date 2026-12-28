# Keep the viewer buildable without the optional JPEG XL SDK.
win32-msvc*:equals(QT_ARCH, x86_64) {
    isEmpty(JXL_ROOT): JXL_ROOT = $$PWD/../build/deps/libjxl/x64-windows
    exists($$JXL_ROOT/lib/jxl.lib) {
        CONFIG += qv_jxl
        JXL_LIBS = jxl jxl_cms brotlicommon brotlidec brotlienc
        for(name, JXL_LIBS) {
            JXL_RUNTIME += $$JXL_ROOT/bin/$${name}.dll
        }
        JXL_LICENSES = $$files($$JXL_ROOT/licenses/LICENSE.*)
    }
}
unix:packagesExist(libjxl libjxl_cms): CONFIG += qv_jxl
