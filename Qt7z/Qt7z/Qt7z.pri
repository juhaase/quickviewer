

#DEFINES += QT7Z_LIBRARY QT7Z_STATIC EXTERNAL_CODECS
DEFINES += QT_DEPRECATED_WARNINGS

win32 {
#    DEFINES += QT7Z_STATIC_LINK
#    DEFINES += UNICODE
#    DEFINES += _UNICODE
#    DEFINES += WIN_LONG_PATH
#    DEFINES += _7ZIP_LARGE_PAGES
#    DEFINES += SUPPORT_DEVICE_FILE
    !CONFIG(debug, debug|release): DEFINES += NDEBUG
#    *g++*: DEFINES += NTDDI_VERSION=NTDDI_VISTA

    SEVENZIP_SDK = $$PWD/7zip
    OPEN_CALLBACK = $$PWD/lib7zip/src/7ZipArchiveOpenCallback.cpp
    LEGACY_GUIDS = $$PWD/lib7zip/src/GUIDs.cpp
    win32-msvc* {
        SDK_PATH = $$clean_path($$PWD/../../build/deps/7zip)
        exists($$SDK_PATH/7ZipArchiveOpenCallback.cpp) {
            SEVENZIP_SDK = $$SDK_PATH
            OPEN_CALLBACK = $$SDK_PATH/7ZipArchiveOpenCallback.cpp
            # HelperFuncs.cpp defines the interface IDs via the new SDK's INITGUID.
            LEGACY_GUIDS =
            HEADERS += $$PWD/lib7zip-compat.h
            QMAKE_CXXFLAGS += -FI$$shell_quote($$shell_path($$PWD/lib7zip-compat.h))
        } else {
            warning("Using the bundled 19.00 adapter. Run scripts/install-7zip.ps1 before release builds.")
        }
    }
    INCLUDEPATH += $$SEVENZIP_SDK $$SEVENZIP_SDK/CPP $$PWD/lib7zip/src

    HEADERS += \
        $$PWD/lib7zip/src/7ZipArchiveOpenCallback.h \
        $$PWD/lib7zip/src/7ZipCodecInfo.h \
        $$PWD/lib7zip/src/7ZipCompressCodecsInfo.h \
        $$PWD/lib7zip/src/7ZipDllHandler.h \
        $$PWD/lib7zip/src/7ZipFormatInfo.h \
        $$PWD/lib7zip/src/7ZipFunctions.h \
        $$PWD/lib7zip/src/7ZipInStreamWrapper.h \
        $$PWD/lib7zip/src/GUIDs.h \
        $$PWD/lib7zip/src/HelperFuncs.h \
        $$PWD/lib7zip/src/OSFunctions.h \
        $$PWD/lib7zip/src/OSFunctions_OS2.h \
        $$PWD/lib7zip/src/OSFunctions_UnixLike.h \
        $$PWD/lib7zip/src/OSFunctions_Win32.h \
        $$PWD/lib7zip/src/lib7zip.h \
        $$files($$SEVENZIP_SDK/CPP/Common/*.h)

    SOURCES += \
        $$PWD/lib7zip/src/7ZipArchive.cpp \
        $$PWD/lib7zip/src/7ZipArchiveItem.cpp \
        $$OPEN_CALLBACK \
        $$PWD/lib7zip/src/7ZipCodecInfo.cpp \
        $$PWD/lib7zip/src/7ZipCompressCodecsInfo.cpp \
        $$PWD/lib7zip/src/7ZipDllHandler.cpp \
        $$PWD/lib7zip/src/7ZipFormatInfo.cpp \
        $$PWD/lib7zip/src/7ZipInStreamWrapper.cpp \
        $$PWD/lib7zip/src/7zipLibrary.cpp \
        $$PWD/lib7zip/src/7ZipObjectPtrArray.cpp \
        $$PWD/lib7zip/src/7ZipOpenArchive.cpp \
        $$PWD/lib7zip/src/HelperFuncs.cpp \
        $$LEGACY_GUIDS \
        $$PWD/lib7zip/src/OSFunctions_OS2.cpp \
        $$PWD/lib7zip/src/OSFunctions_UnixLike.cpp \
        $$PWD/lib7zip/src/OSFunctions_Win32.cpp \
        $$SEVENZIP_SDK/CPP/Common/MyWindows.cpp \
        $$SEVENZIP_SDK/CPP/Windows/PropVariant.cpp \

    PRECOMPILED_HEADER += $$SEVENZIP_SDK/CPP/Common/StdAfx.h $$SEVENZIP_SDK/CPP/Common/MyWindows.h
    precompile_header:!isEmpty(PRECOMPILED_HEADER) {
        DEFINES += USING_PCH
    }
}

unix {
#    DEFINES += QT7Z_STATIC_LINK
    DEFINES += EXTERNAL_CODECS
    DEFINES += _FILE_OFFSET_BITS=64
    DEFINES += _LARGEFILE_SOURCE
    DEFINES += _REENTRANT
    DEFINES += ENV_UNIX
    DEFINES += BREAK_HANDLER
    DEFINES += UNICODE
    DEFINES += _UNICODE
    DEFINES += UNIX_USE_WIN_FILE
#    DEFINES += LOCALE_IS_UTF8
    DEFINES+=USE_LIB7Z_DLL

LIBS += -ldl


   INCLUDEPATH += \
       $$PWD/p7zip \
       $$PWD/p7zip/CPP \
       $$PWD/p7zip/CPP/include_windows \
       $$PWD/p7zip/CPP/7zip/Archive/Common \
       $$PWD/p7zip/CPP/Common \
       $$PWD/lib7zip/src \

    HEADERS += \
        $$PWD/lib7zip/src/7ZipArchiveOpenCallback.h \
        $$PWD/lib7zip/src/7ZipCodecInfo.h \
        $$PWD/lib7zip/src/7ZipCompressCodecsInfo.h \
        $$PWD/lib7zip/src/7ZipDllHandler.h \
        $$PWD/lib7zip/src/7ZipFormatInfo.h \
        $$PWD/lib7zip/src/7ZipFunctions.h \
        $$PWD/lib7zip/src/7ZipInStreamWrapper.h \
        $$PWD/lib7zip/src/HelperFuncs.h \
        $$PWD/lib7zip/src/OSFunctions.h \
        $$PWD/lib7zip/src/OSFunctions_OS2.h \
        $$PWD/lib7zip/src/OSFunctions_UnixLike.h \
        $$PWD/lib7zip/src/OSFunctions_Win32.h \
        $$PWD/lib7zip/src/lib7zip.h \
        $$PWD/p7zip/CPP/Common/AutoPtr.h \
        $$PWD/p7zip/CPP/Common/C_FileIO.h \
        $$PWD/p7zip/CPP/Common/ComTry.h \
        $$PWD/p7zip/CPP/Common/CommandLineParser.h \
        $$PWD/p7zip/CPP/Common/Common.h \
        $$PWD/p7zip/CPP/Common/Defs.h \
        $$PWD/p7zip/CPP/Common/DynLimBuf.h \
        $$PWD/p7zip/CPP/Common/DynamicBuffer.h \
        $$PWD/p7zip/CPP/Common/IntToString.h \
        $$PWD/p7zip/CPP/Common/Lang.h \
        $$PWD/p7zip/CPP/Common/ListFileUtils.h \
        $$PWD/p7zip/CPP/Common/MyBuffer.h \
        $$PWD/p7zip/CPP/Common/MyBuffer2.h \
        $$PWD/p7zip/CPP/Common/MyCom.h \
        $$PWD/p7zip/CPP/Common/MyException.h \
        $$PWD/p7zip/CPP/Common/MyGuidDef.h \
        $$PWD/p7zip/CPP/Common/MyInitGuid.h \
        $$PWD/p7zip/CPP/Common/MyLinux.h \
        $$PWD/p7zip/CPP/Common/MyMap.h \
        $$PWD/p7zip/CPP/Common/MyString.h \
        $$PWD/p7zip/CPP/Common/MyTypes.h \
        $$PWD/p7zip/CPP/Common/MyUnknown.h \
        $$PWD/p7zip/CPP/Common/MyVector.h \
        $$PWD/p7zip/CPP/Common/MyWindows.h \
        $$PWD/p7zip/CPP/Common/MyXml.h \
        $$PWD/p7zip/CPP/Common/NewHandler.h \
        $$PWD/p7zip/CPP/Common/Random.h \
        $$PWD/p7zip/CPP/Common/StdAfx.h \
        $$PWD/p7zip/CPP/Common/StdInStream.h \
        $$PWD/p7zip/CPP/Common/StdOutStream.h \
        $$PWD/p7zip/CPP/Common/StringConvert.h \
        $$PWD/p7zip/CPP/Common/StringToInt.h \
        $$PWD/p7zip/CPP/Common/TextConfig.h \
        $$PWD/p7zip/CPP/Common/UTFConvert.h \
        $$PWD/p7zip/CPP/Common/Wildcard.h \
        $$PWD/p7zip/CPP/myWindows/StdAfx.h \

    SOURCES += \
        $$PWD/lib7zip/src/7ZipArchive.cpp \
        $$PWD/lib7zip/src/7ZipArchiveItem.cpp \
        $$PWD/lib7zip/src/7ZipArchiveOpenCallback.cpp \
        $$PWD/lib7zip/src/7ZipCodecInfo.cpp \
        $$PWD/lib7zip/src/7ZipCompressCodecsInfo.cpp \
        $$PWD/lib7zip/src/7ZipDllHandler.cpp \
        $$PWD/lib7zip/src/7ZipFormatInfo.cpp \
        $$PWD/lib7zip/src/7ZipInStreamWrapper.cpp \
        $$PWD/lib7zip/src/7zipLibrary.cpp \
        $$PWD/lib7zip/src/7ZipObjectPtrArray.cpp \
        $$PWD/lib7zip/src/7ZipOpenArchive.cpp \
        $$PWD/lib7zip/src/HelperFuncs.cpp \
        $$PWD/lib7zip/src/OSFunctions_OS2.cpp \
        $$PWD/lib7zip/src/OSFunctions_UnixLike.cpp \
        $$PWD/lib7zip/src/OSFunctions_Win32.cpp \
        $$PWD/p7zip/CPP/Common/MyWindows.cpp \
        $$PWD/p7zip/CPP/Windows/PropVariant.cpp \

    PRECOMPILED_HEADER += $$PWD/p7zip/CPP/myWindows/StdAfx.h
    precompile_header:!isEmpty(PRECOMPILED_HEADER) {
        DEFINES += USING_PCH
    }
}
