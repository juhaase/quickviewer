#-------------------------------------------------
#
# Project created by QtCreator 2016-05-24T17:06:01
#
#-------------------------------------------------

include(../QVproject.pri)

QT       += core gui concurrent sql svgwidgets
greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

contains(DEFINES, QV_WITHOUT_OPENGL) {
    message(QuickViewer without OpenGL Support)
} else {
    message(QuickViewer with OpenGL Support)
    QT += opengl opengl-private
}

VERSION = 1.4.1

TARGET = QuickViewer
# The opt-in Qt Test driver uses the real main(), models and widgets.
win32:contains(CONFIG, qv_verify) {
    TARGET = tst_viewer
    QT += testlib
    CONFIG += console
    LIBS += -lshell32 -lpsapi
    DEFINES += QV_VERIFY
    INCLUDEPATH += ../qvtest
    HEADERS += ../qvtest/viewermetrics.h
    SOURCES += ../qvtest/tst_viewer.cpp
    INCLUDEPATH += ../AssociateFilesWithQuickViewer
    HEADERS += ../AssociateFilesWithQuickViewer/fileassocdialog.h
    SOURCES += ../AssociateFilesWithQuickViewer/fileassocdialog.cpp
    FORMS += ../AssociateFilesWithQuickViewer/fileassocdialog.ui
}
TEMPLATE = app
CONFIG += plugin

QMAKE_TARGET_COMPANY = KATO Kanryu(k.kanryu@gmail.com)
QMAKE_TARGET_PRODUCT = QuickViewer
QMAKE_TARGET_DESCRIPTION = QuickViewer for folders/archives
QMAKE_TARGET_COPYRIGHT = (C) 2017-2019 KATO Kanryu

DEFINES += \
  APP_VERSION=\\\"$$VERSION\\\" \
  APP_NAME=\\\"$$QMAKE_TARGET_PRODUCT\\\" \

CODECFORSRC = UTF-8

DESTDIR = ../bin
win32-msvc* {
    # System32 precedes PATH. Place this kit's CRT beside the executable,
    # including the local-only Debug CRT for shadow Debug builds.
    redist = $$(VCToolsRedistDir)
    !isEmpty(redist) {
        runtimeDirs = $$files($$clean_path($$redist)/$$TARGET_ARCH/Microsoft.VC*.CRT)
        count(runtimeDirs, 1): msvcRuntime.files = $$files($$runtimeDirs/*.dll)
        CONFIG(debug, debug|release) {
            debugDirs = $$files($$clean_path($$redist)/debug_nonredist/$$TARGET_ARCH/Microsoft.VC*.DebugCRT)
            count(debugDirs, 1): msvcRuntime.files += $$files($$debugDirs/*.dll)
        }
        msvcRuntime.path = $$DESTDIR
        !isEmpty(msvcRuntime.files): COPIES += msvcRuntime
    }
}

INCLUDEPATH += ../ResizeHalf/ResizeHalf
INCLUDEPATH += ../easyexif/easyexif
INCLUDEPATH += ../fileloader
INCLUDEPATH += ../zimg
INCLUDEPATH += ../qsvgrenderer/svg-native-viewer/svgnative/include
INCLUDEPATH += ./src ./src/catalog ./src/widgets ./src/models ./src/folderview
INCLUDEPATH += ./src/qfullscreenframe ./src/qlanguageselector ./src/qnamedpipe ./src/qactionmanager


LIBDIR = ../lib

#LIBS += -L$${LIBDIR}  -leasyexif -lresizehalf -lfileloader -lQt7z -lunrar -lzimg -lzlib -lquazip
LIBS += -L$${LIBDIR}  -leasyexif -lresizehalf -lfileloader -lQt7z -lunrar -lzimg

contains(DEFINES, QV_WITH_LUMINOR) {
    INCLUDEPATH += $$PWD/../luminor
    win32 {
        LIBS += -L$${LUMINOR_BIN_PATH} -lluminor -lluminor_rgba -lhalide_runtime -lqluminor
        win32-msvc* {
            PRE_TARGETDEPS += $$LUMINOR_BIN_PATH/luminor.lib $$LUMINOR_BIN_PATH/luminor_rgba.lib $$LUMINOR_BIN_PATH/halide_runtime.lib
            exists($$LUMINOR_BIN_PATH/Halide.txt) {
                QMAKE_POST_LINK += $$QMAKE_COPY /B $$shell_quote($$shell_path($$LUMINOR_BIN_PATH/Halide.txt)) $$shell_path($$LIBDIR) $$escape_expand(\n\t)
            }
        }
    }
    unix {
        LIBS += -L$${LUMINOR_BIN_PATH} \
                $${LUMINOR_BIN_PATH}/luminor.o \
                $${LUMINOR_BIN_PATH}/luminor_rgba.o \
                $${LUMINOR_BIN_PATH}/halide_runtime.a \
                -lqluminor -ldl
    }
}

win32 {
    win32-msvc* {
        QMAKE_CXXFLAGS += /wd4819
        # nmake cannot infer dependencies from the -l options above.
        QV_LINK_INPUTS = easyexif resizehalf fileloader Qt7z unrar zimg QSVGNative0
        contains(DEFINES, QV_WITH_LUMINOR): QV_LINK_INPUTS += qluminor
        for(lib, QV_LINK_INPUTS): PRE_TARGETDEPS += $$LIBDIR/$${lib}.lib
        # more heap area for x86
        equals(TARGET_ARCH, x86) {
            QMAKE_LFLAGS += /LARGEADDRESSAWARE
        }
    }
    LIBS += -luser32 -ladvapi32 -lShlwapi -loleaut32 -lole32 -luuid -lQSVGNative0

    # copy official 7z.dll to build/bin/
    PRE_TARGETDEPS += $$PWD/../Qt7z/Qt7z/windll/$${TARGET_ARCH}/7z.dll
    QMAKE_POST_LINK += $$QMAKE_COPY /B $$shell_quote($$shell_path($$PWD/../Qt7z/Qt7z/windll/$${TARGET_ARCH}/7z.dll)) $$shell_path($${DESTDIR}) $$escape_expand(\n\t)
    # copy QSVGNative.dll to build/bin/
    QMAKE_POST_LINK += $$QMAKE_COPY /B $$shell_quote($$shell_path($${DESTDIR}/../lib/QSVGNative0.dll)) $$shell_path($${DESTDIR})
}
linux {
    DEFINES += _UNIX
    GCC_MAJOR = 6
    contains(DEFINES, QV_PORTABLE) {
        QMAKE_LFLAGS += -Wl,-rpath,../lib
    } else {
        QMAKE_LFLAGS += -Wl,-rpath,$${QV_LIB_PATH}
    }
}
macos {
    DEFINES += _UNIX
    QMAKE_LFLAGS += -Wl,-rpath,../lib -Wl,-rpath,../Frameworks
    GCC_MAJOR = 6
    # Info.plist variables
    QMAKE_INFO_PLIST = $$PWD/Info.plist
    ICON = $$PWD/icons/quickviewer.icns
    ASSETCATALOG_COMPILER_APPICON_NAME=quickviewer.icns
    EXECTABLE_NAME=QuickViewer
}


SOURCES += \
    src/catalog/catalogwindow.cpp \
    src/catalog/databasesettingdialog.cpp \
    src/catalog/managedatabasedialog.cpp \
    src/catalog/volumeitemmodel.cpp \
    src/exifdialog.cpp \
    src/folderview/folderitemdelegate.cpp \
    src/folderview/folderitemmodel.cpp \
    src/folderview/foldertreeview.cpp \
    src/folderview/folderwindow.cpp \
    src/imageview.cpp \
    src/main.cpp \
    src/mainwindow.cpp \
    src/models/bookprogressmanager.cpp \
    src/models/pagecontent.cpp \
    src/models/pagemanager.cpp \
    src/models/qvapplication.cpp \
    src/models/shadermanager.cpp \
    src/models/thumbnailmanager.cpp \
    src/models/timeorderdcache.cpp \
    src/optionsdialog.cpp \
    src/renamedialog.cpp \
    src/widgets/flowlayout.cpp \
    src/widgets/pageslider.cpp \
    src/qlanguageselector/qlanguageselector.cpp \
    src/qnamedpipe/qnamedpipe.cpp \
    src/qfullscreenframe/qinnerframe.cpp \
    src/models/qvmovie.cpp \
    src/models/volumemanager.cpp \
    src/models/volumemanagerbuilder.cpp \
    src/qactionmanager/keyconfigdialog.cpp \
    src/qactionmanager/mouseconfigdialog.cpp \
    src/qactionmanager/qactionmanager.cpp \
    src/qactionmanager/qmousesequence.cpp \
    src/qactionmanager/shortcutbutton.cpp \
    src/models/imagestring.cpp \
    src/brightnesswindow.cpp \
    src/models/fileoperator.cpp \
    src/qlanguageselector/qtexttranslator.cpp \
    src/models/qvimagemetadata.cpp


HEADERS  += \
    src/catalog/catalogwindow.h \
    src/catalog/databasesettingdialog.h \
    src/catalog/managedatabasedialog.h \
    src/catalog/qc_init.h \
    src/catalog/volumeitemmodel.h \
    src/exifdialog.h \
    src/folderview/folderitemdelegate.h \
    src/folderview/folderitemmodel.h \
    src/folderview/foldertreeview.h \
    src/folderview/folderwindow.h \
    src/imageview.h \
    src/mainwindow.h \
    src/models/bookprogressmanager.h \
    src/models/pagecontent.h \
    src/models/pagemanager.h \
    src/models/qvapplication.h \
    src/models/shadermanager.h \
    src/models/thumbnailmanager.h \
    src/models/timeorderdcache.h \
    src/optionsdialog.h \
    src/qv_init.h \
    src/renamedialog.h \
    src/stdafx.h \
    src/widgets/flowlayout.h \
    src/widgets/pageslider.h \
    src/qlanguageselector/qlanguageselector.h \
    src/qnamedpipe/qnamedpipe.h \
    src/qfullscreenframe/qinnerframe.h \
    src/models/qvmovie.h \
    src/models/volumemanager.h \
    src/models/volumemanagerbuilder.h \
    src/qactionmanager/keyconfigdialog.h \
    src/qactionmanager/mouseconfigdialog.h \
    src/qactionmanager/qactionmanager.h \
    src/qactionmanager/qmousesequence.h \
    src/qactionmanager/shortcutbutton.h \
    src/models/imagestring.h \
    src/brightnesswindow.h \
    src/models/fileoperator.h \
    src/qlanguageselector/qtexttranslator.h \
    src/models/qvimagemetadata.h

win32 {
    INCLUDEPATH += ../AssociateFilesWithQuickViewer
    SOURCES += src/mainwindowforwindows.cpp ../AssociateFilesWithQuickViewer/fileassocdialog.cpp
    HEADERS += src/mainwindowforwindows.h ../AssociateFilesWithQuickViewer/fileassocdialog.h
    *g++*: DEFINES += NTDDI_VERSION=NTDDI_VISTA

}


PRECOMPILED_HEADER += src/stdafx.h
precompile_header:!isEmpty(PRECOMPILED_HEADER) {
    DEFINES += USING_PCH
}

FORMS    += \
    src/mainwindow.ui \
    src/exifdialog.ui \
    src/qactionmanager/keyconfigdialog.ui \
    src/catalog/cataloglist.ui \
    src/catalog/catalogwindow.ui \
    src/catalog/createdb.ui \
    src/folderview/folderwindow.ui \
    src/optionsdialog.ui \
    src/renamedialog.ui \
    ../AssociateFilesWithQuickViewer/fileassocdialog.ui \
    src/brightnesswindow.ui

RESOURCES += toolbar.qrc \
    themes.qrc

!CONFIG(debug, debug|release) {
    win32 {
        RESOURCES += qtconf-win.qrc
    }
    linux : contains(DEFINES, QV_PORTABLE) {
        RESOURCES += qtconf-linux-appimage.qrc
    }
    linux : !contains(DEFINES, QV_PORTABLE) {
#        RESOURCES += qtconf-linux.qrc
    }
    macos {
        RESOURCES += qtconf-macos.qrc
    }
}

RC_ICONS = icons/appicon.ico


DISTFILES += \
    translations/quickviewer_ja.qm \
    translations/quickviewer_es.qm \
    translations/quickviewer_zh.qm \
    translations/quickviewer_el.qm \
    translations/quickviewer_fr.qm \
    translations/quickviewer_ru.qm \
    translations/quickviewer_ar.qm \

# Shaders will be installed into DIST_DIR/shaders
SHADERS += \
    shaders/bicubic.frag \
    shaders/lanczos.frag \

DBS += \
    database/schema.sql \

OTHER_FILES  += qt.conf $$DBS

DBBIN += \
    database/thumbnail.sqlite3.db \

DBDIR += database/

!greaterThan(QT_MAJOR_VERSION, 4) {
    defineReplace(shell_path) {
        path = $$1
        return($$replace(path, "/", "\\"))
    }
}


# win32 depoying, please add 'jom install' into build setting on qt-creator
win32 : !CONFIG(debug, debug|release) {
    mingw {
        MY_DEFAULT_INSTALL = ../../QuickViewer-$${VERSION}-mingw-$${TARGET_ARCH}

        install_target.files = $${DESTDIR}/QuickViewer.exe $${DESTDIR}/AssociateFilesWithQuickViewer.exe $${LIBDIR}/QSVGNative0.dll $${LIBDIR}/fileloader.dll $$PWD/../Qt7z/Qt7z/windll/$${TARGET_ARCH}/7z.dll

        INSTALLS += install_target install_deploy_files install_translations install_assoc_icons
    } else {
        contains(DEFINES, QV_PORTABLE) {
            MY_DEFAULT_INSTALL = ../../QuickViewer-portable-$${VERSION}-$${TARGET_ARCH}
        } else {
            MY_DEFAULT_INSTALL = ../../QuickViewer-$${VERSION}/$${TARGET_ARCH}
        }

        install_target.path = $${MY_DEFAULT_INSTALL}
        #   install_target.files += $${DESTDIR}/QuickViewer.exe $${DESTDIR}/AssociateFilesWithQuickViewer.exe $${LIBDIR}/fileloader.dll
        # These targets do not exist yet when configuring a fresh shadow build.
        install_target.CONFIG += no_check_exist
        install_target.files = \
            $$OUT_PWD/$$DESTDIR/QuickViewer.exe \
            $$OUT_PWD/$$DESTDIR/AssociateFilesWithQuickViewer.exe \
            $$OUT_PWD/$$LIBDIR/QSVGNative0.dll \
            $$PWD/../Qt7z/Qt7z/windll/$${TARGET_ARCH}/7z.dll \

        install_qrawspeed.path = $${MY_DEFAULT_INSTALL}/imageformats
        install_qrawspeed.files = \
            ../../../qrawspeed/imageformats-$${TARGET_ARCH}/qrawspeed0.dll \
            ../../../qrawspeed/imageformats-$${TARGET_ARCH}/qapng.dll \
            ../../../qrawspeed/imageformats-$${TARGET_ARCH}/qjp2.dll \
            ../../../qrawspeed/imageformats-$${TARGET_ARCH}/qdds.dll \
            ../../../qrawspeed/imageformats-$${TARGET_ARCH}/qjpegxr.dll \

#            ../../../qrawspeed/imageformats-$${TARGET_ARCH}/qlodepng0.dll \

        !qv_without_jxl {
            include(../qjxl/libjxl.pri)
            install_target.files += $$JXL_RUNTIME
            install_qjxl.path = $$MY_DEFAULT_INSTALL/imageformats
            install_qjxl.files = $$OUT_PWD/$$DESTDIR/imageformats/qjxl.dll
            install_qjxl.CONFIG += no_check_exist
            install_jxl_licenses.path = $$MY_DEFAULT_INSTALL/licenses/libjxl
            install_jxl_licenses.files = $$JXL_LICENSES
            INSTALLS += install_qjxl install_jxl_licenses
            install_nsis.depends += install_install_qjxl install_install_jxl_licenses
        }

        !qv_without_heif {
            include(../qheif/libheif.pri)
            install_target.files += $$HEIF_RUNTIME
            install_qheif.path = $$MY_DEFAULT_INSTALL/imageformats
            install_qheif.files = $$OUT_PWD/$$DESTDIR/imageformats/qheif.dll
            install_qheif.CONFIG += no_check_exist
            install_heif_licenses.path = $$MY_DEFAULT_INSTALL/licenses/libheif
            install_heif_licenses.files = $$HEIF_LICENSES
            INSTALLS += install_qheif install_heif_licenses
            install_nsis.depends += install_install_qheif install_install_heif_licenses
        }

        !isEmpty(msvcRuntime.files) {
            install_msvcrt.path = $${MY_DEFAULT_INSTALL}
            install_msvcrt.removefiles = $$shell_path($${MY_DEFAULT_INSTALL}/vc_redist.$${TARGET_ARCH}.exe)
            install_msvcrt.commands = -$(DEL_FILE) "$${install_msvcrt.removefiles}"
            install_msvcrt.depends = install_install_deploy_files
            install_msvcrt.files = $msvcRuntime.files
            INSTALLS += install_msvcrt
        }

        INSTALLS += install_target install_deploy_files install_translations install_translations2 install_qrawspeed install_assoc_icons
    }
    install_deploy_files.path = $${MY_DEFAULT_INSTALL}
    install_deploy_files.files = \
        $${PWD}/../README.md \
        $${PWD}/../LICENSE

    install_deploy_files.commands = $$shell_path($$[QT_INSTALL_BINS]/windeployqt) --release --compiler-runtime $$shell_path($${MY_DEFAULT_INSTALL}/QuickViewer.exe)

    install_translations.path = $${MY_DEFAULT_INSTALL}/translations
    install_translations.commands = $$shell_path($$[QT_INSTALL_BINS]/../../../Tools/QtCreator/bin/qbs) resolve -f $${PWD}/translations/maketransconf.qbs qbs.installRoot:$${MY_DEFAULT_INSTALL}
    install_translations.files = \
        $${PWD}/translations/languages.ini \
        $${PWD}/translations/quickviewer_ja.qm \
        $${PWD}/translations/quickviewer_es.qm \
        $${PWD}/translations/quickviewer_zh.qm \
        $${PWD}/translations/quickviewer_el.qm \
        $${PWD}/translations/quickviewer_fr.qm \
        $${PWD}/translations/quickviewer_ru.qm \
        $${PWD}/translations/quickviewer_ar.qm \
        $${PWD}/translations/qt_el.qm \

    install_translations2.path = $${MY_DEFAULT_INSTALL}/translations
    install_translations2.commands = $$shell_path($$[QT_INSTALL_BINS]/../../../Tools/QtCreator/bin/qbs) -f $${PWD}/translations/maketransconf.qbs qbs.installRoot:$${MY_DEFAULT_INSTALL}
    install_translations2.depends = install_install_translations
    install_translations2.files = \
        $$[QT_INSTALL_TRANSLATIONS]/qt_zh_CN.qm \

    install_assoc_icons.path = $${MY_DEFAULT_INSTALL}/iconengines
    install_assoc_icons.files = \
        ../AssociateFilesWithQuickViewer/icons/qv_apng.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_bmp.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_dds.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_gif.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_icon.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_jpeg.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_png.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_raw.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_tga.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_tiff.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_webp.ico \

    install_shaders.path = $${MY_DEFAULT_INSTALL}/shaders
    install_shaders.files = $$SHADERS
    install_db.path = $${MY_DEFAULT_INSTALL}/database
    install_db.depends = install_install_assoc_icons
    install_db.files = \
        $$DBS \
        $$DBBIN \

    INSTALLS += install_db

    # The x64 installer packages the viewer, association helper and both codec plugins.
    win32-msvc*:equals(QT_ARCH, x86_64):!qv_without_jxl:!qv_without_heif {
        install_nsis.path = $$MY_DEFAULT_INSTALL/..
        install_nsis.commands = powershell.exe -NoProfile -File $$shell_quote($$shell_path($$PWD/../scripts/package-windows.ps1)) -BuildDir $$shell_quote($$shell_path($$OUT_PWD/..))
        install_nsis.depends += install_install_target install_install_db install_install_deploy_files
        INSTALLS += install_nsis
    }

    !contains(DEFINES, QV_WITHOUT_OPENGL) {
        INSTALLS += install_shaders
    }
    greaterThan(QT_MAJOR_VERSION, 4):greaterThan(QT_MINOR_VERSION, 8):win32 {
        install_direct2d.path = $${MY_DEFAULT_INSTALL}/platforms
        install_direct2d.files = $$[QT_INSTALL_PLUGINS]/platforms/qdirect2d.dll
        INSTALLS += install_direct2d
    }

}

# linuxdeployqt is required.
linux : !CONFIG(debug, debug|release) : contains(DEFINES, QV_PORTABLE) {

    APPDIR = QuickViewer-$${VERSION}-$${TARGET_ARCH}.AppDir
    APPIMAGE = QuickViewer-$${VERSION}-$${TARGET_ARCH}.AppImage
    MY_DEFAULT_INSTALL = $${OUT_PWD}/../../$${APPDIR}
    message(DESTDIR $${DESTDIR})

    # for(var, $$list($$enumerate_vars())) {
    #   message($$var)
    #   message($$eval($$var))
    # }

    install_target.files = \
        $${OUT_PWD}/../bin/QuickViewer \
        $${OUT_PWD}/../../bundle/7z.so \

    install_target.path = $${MY_DEFAULT_INSTALL}/usr/bin

    install_libs.files = \
        $${OUT_PWD}/../lib/libfileloader.so.1 \

    install_libs.path = $${MY_DEFAULT_INSTALL}/usr/lib

    install_desktop.files = \
        $${PWD}/QuickViewer.desktop \
        $${PWD}/../docs/quickviewer.png \

    install_desktop.path = $${MY_DEFAULT_INSTALL}

    install_deploy_files.path = $${MY_DEFAULT_INSTALL}
    install_deploy_files.files = \
        $${PWD}/../README.md \
        $${PWD}/../LICENSE \

    install_deploy_files.commands = linuxdeployqt $${MY_DEFAULT_INSTALL}/QuickViewer.desktop -qmake=$$[QT_INSTALL_BINS]/qmake -bundle-non-qt-libs -exclude-libs=libqsqlmimer,libqsqlmysql,libqsqlodbc,libqsqlpsql
    install_deploy_files.depends = install_install_target install_install_libs install_install_desktop

#    install_translations.commands = ldd $${MY_DEFAULT_INSTALL}/usr/bin/QuickViewer | awk \'\$$1==\"libstdc++.so.$${GCC_MAJOR}\" {print \$$3}\' | xargs cp -t $${MY_DEFAULT_INSTALL}/usr/lib

    install_translations.path = $${MY_DEFAULT_INSTALL}/translations
    install_translations.files = \
        $${PWD}/translations/languages.ini \
        $${PWD}/translations/quickviewer_ja.qm \
        $${PWD}/translations/quickviewer_es.qm \
        $${PWD}/translations/quickviewer_zh.qm \
        $${PWD}/translations/quickviewer_el.qm \
        $${PWD}/translations/quickviewer_fr.qm \
        $${PWD}/translations/quickviewer_ru.qm \
        $${PWD}/translations/quickviewer_ar.qm \
        $${PWD}/translations/qt_el.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qt_zh_CN.qm \

    install_assoc_icons.path = $${MY_DEFAULT_INSTALL}/usr/shared/icons
    install_assoc_icons.files = \
        ../AssociateFilesWithQuickViewer/icons/qv_apng.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_bmp.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_dds.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_gif.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_icon.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_jpeg.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_png.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_raw.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_tga.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_tiff.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_webp.ico \

    install_appimage.path = $${MY_DEFAULT_INSTALL}/..
    install_appimage.files = $${APPIMAGE}
    install_appimage.commands = appimagetool $${MY_DEFAULT_INSTALL} $${MY_DEFAULT_INSTALL}/../$${APPIMAGE}
    install_appimage.depends = install_install_deploy_files install_install_translations install_install_assoc_icons install_install_db

    INSTALLS += install_target install_libs install_desktop install_deploy_files install_apprun install_translations install_assoc_icons install_appimage

#    contains(DEFINES, QV_PORTABLE) {
#        install_deploy_files.files += $${PWD}/AppRun
#        install_deploy_files.files -= $${PWD}/../LICENSE

#        install_apprun.path = $${MY_DEFAULT_INSTALL}
#        install_apprun.files = $${PWD}/../LICENSE
#        install_apprun.commands = chmod 755 $${MY_DEFAULT_INSTALL}/AppRun
#        install_apprun.depends = install_install_deploy_files
#    }

    install_shaders.path = $${MY_DEFAULT_INSTALL}/shared/shaders
    install_shaders.files = $$SHADERS
    install_db.path = $${MY_DEFAULT_INSTALL}/var/database
    install_db.files = $$DBS $$DBBIN

    INSTALLS += install_db
    !contains(DEFINES, QV_WITHOUT_OPENGL) {
        INSTALLS += install_shaders
    }
}

# not portable, install into /usr/local/bin
linux : !CONFIG(debug, debug|release) : !contains(DEFINES, QV_PORTABLE) {
    APPDIR = QuickViewer-$${VERSION}-$${TARGET_ARCH}.AppDir
    APPIMAGE = QuickViewer-$${VERSION}-$${TARGET_ARCH}.AppImage
    MY_DEFAULT_INSTALL = ../../$${APPDIR}

    install_target.files = $${DESTDIR}/QuickViewer
    install_target.path = $${QV_BIN_PATH}

    install_libs.files = \
        $${DESTDIR}/../lib/libfileloader.so.1 \
        $${DESTDIR}/../lib/lib7z.so \

    install_libs.path = $${QV_LIB_PATH}


    install_deploy_files.path = $${QV_SHARED_PATH}/QuickViewer
    install_deploy_files.files = \
        $${PWD}/../README.md \
        $${PWD}/../LICENSE \

    install_deploy_files.depends = install_install_target install_install_libs

    install_translations.path = $$[QT_INSTALL_TRANSLATIONS]
    install_translations.files = \
        $${PWD}/translations/languages.ini \
        $${PWD}/translations/quickviewer_ja.qm \
        $${PWD}/translations/quickviewer_es.qm \
        $${PWD}/translations/quickviewer_zh.qm \
        $${PWD}/translations/quickviewer_el.qm \
        $${PWD}/translations/quickviewer_fr.qm \
        $${PWD}/translations/quickviewer_ru.qm \
        $${PWD}/translations/quickviewer_ar.qm \
        $${PWD}/translations/qt_el.qm

    install_assoc_icons.path = $${QV_SHARED_PATH}/QuickViewer/icons
    install_assoc_icons.files = \
        ../AssociateFilesWithQuickViewer/icons/qv_apng.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_bmp.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_dds.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_gif.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_icon.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_jpeg.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_png.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_raw.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_tga.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_tiff.ico \
        ../AssociateFilesWithQuickViewer/icons/qv_webp.ico \

    INSTALLS += install_target install_libs install_deploy_files install_translations install_assoc_icons
}

macos : !CONFIG(debug, debug|release) {
    APPDIR = QuickViewer.app
    APPIMAGE = QuickViewer-$${VERSION}-$${TARGET_ARCH}.dmg
    MY_DEFAULT_INSTALL = ../../$${APPDIR}

    install_target.files = $${DESTDIR}/$${APPDIR}
    install_target.path = ../../

    install_libs.files = $${DESTDIR}/../lib/lib7z.1.0.dylib $${DESTDIR}/../lib/libfileloader.1.0.dylib
    install_libs.commands = cp -rfp $${DESTDIR}/$${APPDIR} ../../
    install_libs.path = $${MY_DEFAULT_INSTALL}/Contents/Frameworks

    install_deploy_files.path = $${MY_DEFAULT_INSTALL}/Contents
    install_deploy_files.files = $${PWD}/../README.md
    install_deploy_files.commands = $$shell_path($$[QT_INSTALL_BINS]/macdeployqt) $${MY_DEFAULT_INSTALL} -libpath=$$shell_quote($$OUT_PWD/../lib)
    install_deploy_files.depends = install_install_target install_install_libs

    install_translations.path = $${MY_DEFAULT_INSTALL}/Contents/Resources/translations
    install_translations.commands = rm -f $${MY_DEFAULT_INSTALL}/Contents/PlugIns/sqldrivers/libqsqlmysql.dylib $${MY_DEFAULT_INSTALL}/Contents/PlugIns/sqldrivers/libqsqlpsql.dylib
    install_translations.files = \
        $${PWD}/translations/languages.ini \
        $${PWD}/translations/quickviewer_ja.qm \
        $${PWD}/translations/quickviewer_es.qm \
        $${PWD}/translations/quickviewer_zh.qm \
        $${PWD}/translations/quickviewer_el.qm \
        $${PWD}/translations/quickviewer_fr.qm \
        $${PWD}/translations/quickviewer_ru.qm \
        $${PWD}/translations/quickviewer_ar.qm \
        $${PWD}/translations/qt_el.qm \
        $$[QT_INSTALL_TRANSLATIONS]/qt_zh_CN.qm \

    install_dmg.path = $${MY_DEFAULT_INSTALL}/..
    install_dmg.files = $${APPIMAGE}
    install_dmg.commands = $$shell_path($$[QT_INSTALL_BINS]/macdeployqt) $${MY_DEFAULT_INSTALL} -no-plugins -no-strip -dmg
    install_dmg.depends = install_install_deploy_files install_install_translations install_install_db

    install_rename_dmg.path = $${MY_DEFAULT_INSTALL}/Contents
    install_rename_dmg.files = test
    install_rename_dmg.commands = mv ../../QuickViewer.dmg ../../$${APPIMAGE}
    install_rename_dmg.depends = install_install_dmg

    INSTALLS += install_target install_libs install_desktop install_deploy_files install_translations install_db install_dmg install_rename_dmg

    install_shaders.path = $${MY_DEFAULT_INSTALL}/shared/shaders
    install_shaders.files = $${MY_DEFAULT_INSTALL}/Contents/Resources/shaders
    install_db.path = $${MY_DEFAULT_INSTALL}/Contents/Resources
    install_db.files = $$DBS $$DBBIN

    INSTALLS += install_db
    !contains(DEFINES, QV_WITHOUT_OPENGL) {
        INSTALLS += install_shaders
    }
}

# These are QuickViewer plugins. Qt's deployment tools cannot discover
# the readers or their decoder dependencies from the executable alone.
linux|macos {
    !qv_without_jxl: codec_plugins += qjxl
    !qv_without_heif: codec_plugins += qheif
}

linux:!CONFIG(debug, debug|release):!isEmpty(codec_plugins) {
    contains(DEFINES, QV_PORTABLE) {
        install_codecs.path = $$MY_DEFAULT_INSTALL/usr/plugins/imageformats
        install_deploy_files.depends += install_install_codecs
    } else {
        install_codecs.path = $$QV_BIN_PATH/imageformats
    }
    for(plugin, codec_plugins) {
        install_codecs.files += $$OUT_PWD/../bin/imageformats/lib$${plugin}.so
        contains(DEFINES, QV_PORTABLE): install_deploy_files.commands += -executable=$$shell_quote($$install_codecs.path/lib$${plugin}.so)
    }
    install_codecs.CONFIG += no_check_exist
    INSTALLS += install_codecs
}

macos:!isEmpty(codec_plugins) {
    codec_bundle.path = Contents/PlugIns/imageformats
    for(plugin, codec_plugins) {
        codec_bundle.files += $$OUT_PWD/../bin/imageformats/lib$${plugin}.dylib
        !CONFIG(debug, debug|release): install_deploy_files.commands += -executable=$$shell_quote($$MY_DEFAULT_INSTALL/$$codec_bundle.path/lib$${plugin}.dylib)
    }
    QMAKE_BUNDLE_DATA += codec_bundle
}

OTHER_FILES += SHADERS

