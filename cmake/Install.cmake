if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_BUILD_TYPE STREQUAL "Release" AND QV_WITH_JXL AND QV_WITH_HEIF)
    add_custom_target(package-windows
        COMMAND pwsh.exe -NoProfile -File "${PROJECT_SOURCE_DIR}/scripts/package-windows.ps1" -BuildDir "${PROJECT_BINARY_DIR}"
        DEPENDS QuickViewer AssociateFilesWithQuickViewer VERBATIM USES_TERMINAL)
endif()

if(NOT UNIX)
    return()
endif()

# A portable install prefix is the AppDir on Linux and the bundle's parent on macOS.
if(APPLE)
    set(app QuickViewer.app/Contents)
    set(libs ${app}/Frameworks)
    set(plugins ${app}/PlugIns/imageformats)
    set(data ${app}/Resources)
    set(translations ${data}/translations)
    set_target_properties(QuickViewer PROPERTIES INSTALL_RPATH "@executable_path/../Frameworks")
    install(TARGETS QuickViewer BUNDLE DESTINATION .)
elseif(QV_PORTABLE)
    set(libs usr/lib)
    set(plugins usr/plugins/imageformats)
    set(data .)
    set(translations translations)
    set_target_properties(QuickViewer PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
    install(TARGETS QuickViewer RUNTIME DESTINATION usr/bin)
    install(FILES QuickViewer/QuickViewer.desktop docs/quickviewer.png DESTINATION .)
    install(PROGRAMS QuickViewer/AppRun DESTINATION .)
    install(DIRECTORY QuickViewer/database/ DESTINATION var/database FILES_MATCHING PATTERN "*.sql" PATTERN "*.db")
    install(DIRECTORY AssociateFilesWithQuickViewer/icons/ DESTINATION usr/shared/icons FILES_MATCHING PATTERN "*.ico")
else()
    include(GNUInstallDirs)
    set(libs "${CMAKE_INSTALL_LIBDIR}")
    set(plugins "${CMAKE_INSTALL_BINDIR}/imageformats")
    set(data "${CMAKE_INSTALL_DATADIR}/QuickViewer")
    set(translations "${CMAKE_INSTALL_BINDIR}/translations")
    set_target_properties(QuickViewer PROPERTIES INSTALL_RPATH "$ORIGIN/../${libs}")
    install(TARGETS QuickViewer RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

install(TARGETS QSVGNative LIBRARY DESTINATION "${libs}")
install(FILES LICENSE README.md DESTINATION "${data}")
install(DIRECTORY QuickViewer/translations/ DESTINATION "${translations}"
    FILES_MATCHING PATTERN "*.qm" PATTERN "languages.ini")
install(DIRECTORY QuickViewer/shaders DESTINATION "${data}")
if(APPLE OR NOT QV_PORTABLE)
    install(FILES QuickViewer/database/schema.sql QuickViewer/database/thumbnail.sqlite3.db DESTINATION "${data}")
endif()
foreach(plugin qjxl qheif)
    if(TARGET ${plugin})
        if(APPLE)
            set_target_properties(${plugin} PROPERTIES SUFFIX ".dylib")
        endif()
        install(TARGETS ${plugin} LIBRARY DESTINATION "${plugins}")
        list(APPEND deploy_plugins "-executable=${PROJECT_BINARY_DIR}/stage/${plugins}/$<TARGET_FILE_NAME:${plugin}>")
    endif()
endforeach()

set(stage "${PROJECT_BINARY_DIR}/stage")
if(APPLE)
    add_custom_target(package-dmg
        COMMAND "${CMAKE_COMMAND}" --install "${PROJECT_BINARY_DIR}" --prefix "${stage}"
        COMMAND macdeployqt "${stage}/QuickViewer.app" ${deploy_plugins} -dmg
        DEPENDS QuickViewer VERBATIM USES_TERMINAL)
elseif(QV_PORTABLE)
    add_custom_target(package-appimage
        COMMAND "${CMAKE_COMMAND}" --install "${PROJECT_BINARY_DIR}" --prefix "${stage}"
        COMMAND linuxdeployqt "${stage}/QuickViewer.desktop" ${deploy_plugins} -bundle-non-qt-libs
            -exclude-libs=libqsqlmimer,libqsqlmysql,libqsqlodbc,libqsqlpsql
        COMMAND appimagetool "${stage}" "QuickViewer-${PROJECT_VERSION}-${CMAKE_SYSTEM_PROCESSOR}.AppImage"
        DEPENDS QuickViewer VERBATIM USES_TERMINAL)
endif()
