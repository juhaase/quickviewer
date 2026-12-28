# A normal build must include this reader. The top-level project handles opt-outs.
win32 {
    win32-msvc*:equals(QT_ARCH, x86_64):isEmpty(HEIF_ROOT): HEIF_ROOT = $$PWD/../build/deps/libheif
    HEIF_REQUIRED = include/libheif/heif.h include/libheif/heif_sequences.h lib/heif.lib
    include(../scripts/codec-sdk.pri)
    HEIF_RUNTIME = $$qvCodecRuntime(heif, $$HEIF_ROOT, $$HEIF_REQUIRED, $$cat($$PWD/runtime.txt, lines))
    HEIF_LICENSES = $$files($$HEIF_ROOT/licenses/*)
    isEmpty(HEIF_LICENSES): error("Missing libheif notices in $$HEIF_ROOT/licenses.")
} else:!packagesExist("libheif >= 1.23.7") {
    error("Install libheif 1.23.7 or newer with HEVC and AV1 development files for pkg-config or use CONFIG+=qv_without_heif. See HowToBuild.md.")
}
