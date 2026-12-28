# A normal build must include this reader. The top-level project handles opt-outs.
win32 {
    win32-msvc*:equals(QT_ARCH, x86_64):isEmpty(JXL_ROOT): JXL_ROOT = $$PWD/../build/deps/libjxl/x64-windows
    JXL_REQUIRED = include/jxl/cms.h include/jxl/decode_cxx.h include/jxl/encode.h lib/jxl.lib lib/jxl_cms.lib
    include(../scripts/codec-sdk.pri)
    JXL_RUNTIME = $$qvCodecRuntime(jxl, $$JXL_ROOT, $$JXL_REQUIRED, $$cat($$PWD/runtime.txt, lines))
    JXL_LICENSES = $$files($$JXL_ROOT/licenses/*)
    isEmpty(JXL_LICENSES): error("Missing libjxl notices in $$JXL_ROOT/licenses.")
} else:!packagesExist(libjxl libjxl_cms) {
    error("Install libjxl and libjxl_cms development files for pkg-config or use CONFIG+=qv_without_jxl. See HowToBuild.md.")
}
