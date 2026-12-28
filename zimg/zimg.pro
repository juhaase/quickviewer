QT += core gui
TARGET = zimg
TEMPLATE = lib
CONFIG += staticlib c++17 warn_off
DESTDIR = ../lib

zimg_src = $$PWD/zimg/src/zimg
INCLUDEPATH += $$zimg_src $$PWD/zimg/src/testcommon
SOURCES += qzimg.cpp
HEADERS += qzimg.h

# Match the portable and architecture-specific groups in zimg/Makefile.am.
modules = api colorspace common depth graph resize unresize
for(module, modules) {
    SOURCES += $$files($$zimg_src/$$module/*.cpp)
}

msvc {
    QMAKE_CXXFLAGS += /wd4819 /wd4996
    CONFIG(release, debug|release): QMAKE_CXXFLAGS += /GL /Gy /Gd /Oi
}

simd_modules = colorspace common depth resize
equals(QT_ARCH, x86_64)|equals(QT_ARCH, i386) {
    DEFINES += ZIMG_X86
    SOURCES += $$zimg_src/common/x86/x86util.cpp
    for(module, simd_modules) {
        SOURCES += $$files($$zimg_src/$$module/x86/*_x86.cpp)
    }

    # Keep vector instructions out of dispatch and portable code. Each file
    # suffix denotes the minimum CPU features checked by zimg at runtime.
    variants = sse sse2 avx ivb avx2
    msvc {
        avx_flags = /arch:AVX
        ivb_flags = /arch:AVX
        avx2_flags = /arch:AVX2
        greaterThan(QMAKE_MSC_VER, 1927) {
            DEFINES += ZIMG_X86_AVX512
            variants += avx512 avx512_vnni
            avx512_flags = /arch:AVX512
            avx512_vnni_flags = /arch:AVX512
        }
    } else {
        sse_flags = -msse
        sse2_flags = -msse2
        avx_flags = -mavx
        ivb_flags = -mavx -mf16c
        avx2_flags = -mavx2 -mf16c -mfma
    }

    # A single-configuration shadow build may leave OBJECTS_DIR unset.
    # qmake needs an explicit directory to expand the custom output path.
    isEmpty(OBJECTS_DIR) {
        CONFIG(debug, debug|release): OBJECTS_DIR = debug/
        else: OBJECTS_DIR = release/
    }
    for(variant, variants) {
        for(module, simd_modules) {
            $${variant}_sources += $$files($$zimg_src/$$module/x86/*_$${variant}.cpp)
        }
        flags = $$eval($${variant}_flags)
        isEmpty(flags) {
            SOURCES += $$eval($${variant}_sources)
        } else {
            $${variant}.input = $${variant}_sources
            $${variant}.output = ${QMAKE_VAR_OBJECTS_DIR}${QMAKE_FILE_IN_BASE}$${first(QMAKE_EXT_OBJ)}
            $${variant}.dependency_type = TYPE_C
            $${variant}.variable_out = OBJECTS
            $${variant}.commands = $$QMAKE_CXX -c $(CXXFLAGS) $$flags $(INCPATH) ${QMAKE_FILE_IN}
            msvc: $${variant}.commands += -Fo${QMAKE_FILE_OUT}
            else: $${variant}.commands += -o ${QMAKE_FILE_OUT}
            QMAKE_EXTRA_COMPILERS += $$variant
        }
    }
} else:equals(QT_ARCH, arm64) {
    DEFINES += ZIMG_ARM
    for(module, simd_modules) {
        SOURCES += $$files($$zimg_src/$$module/arm/*.cpp)
    }
}
