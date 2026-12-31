set(src "${CMAKE_CURRENT_SOURCE_DIR}/src")
set(assoc "${PROJECT_SOURCE_DIR}/AssociateFilesWithQuickViewer")
set(languages src/qlanguageselector/qlanguageselector.cpp src/qlanguageselector/qtexttranslator.cpp)
set(viewer_sources
    src/main.cpp src/mainwindow.cpp src/imageview.cpp src/viewerinput.cpp src/viewershortcuts.cpp src/qv_init.h
    src/brightnesswindow.cpp src/exifdialog.cpp src/optionsdialog.cpp src/renamedialog.cpp
    src/catalog/catalogwindow.cpp src/catalog/databasesettingdialog.cpp
    src/catalog/managedatabasedialog.cpp src/catalog/volumeitemmodel.cpp
    src/folderview/folderitemdelegate.cpp src/folderview/folderitemmodel.cpp
    src/folderview/foldertreeview.cpp src/folderview/folderwindow.cpp
    src/models/bookprogressmanager.cpp src/models/fileoperator.cpp src/models/foldercomparison.cpp
    src/models/catalog/catalogfilter.cpp src/models/catalog/catalogstore.cpp src/models/catalog/catalogtitle.cpp
    src/models/catalog/catalogwriter.cpp src/models/catalog/volumescan.cpp
    src/models/imagecontent.cpp src/models/imagedecoder.cpp src/models/imagestring.cpp src/models/printresolution.cpp
    src/models/pagemanager.cpp src/models/qvapplication.cpp src/models/qvimagemetadata.cpp src/models/qvmovie.cpp
    src/rendering/pagecontent.cpp src/rendering/pagelayout.cpp src/rendering/shadermanager.cpp
    src/rendering/viewportraster.cpp
    src/models/pagethumbnails.cpp src/models/thumbnailmanager.cpp src/models/viewerprofile.cpp
    src/models/volumelocation.cpp src/models/volumemanager.cpp src/models/volumemanagerbuilder.cpp
    src/widgets/comparisondialog.cpp src/widgets/destinationactions.cpp src/widgets/flowlayout.cpp
    src/widgets/pageslider.cpp src/widgets/thumbnailbrowser.cpp
    src/qfullscreenframe/qinnerframe.cpp ${languages}
    src/shortcuts/keyconfigdialog.cpp src/shortcuts/mouseconfigdialog.cpp src/shortcuts/shortcutdialog.h
    src/qactionmanager/qactionmanager.cpp src/qactionmanager/qmousesequence.cpp
    src/qactionmanager/shortcutbutton.cpp toolbar.qrc themes.qrc)
if(WIN32)
    list(APPEND viewer_sources src/mainwindowforwindows.cpp "${assoc}/fileassocdialog.cpp")
    set(conf win)
else()
    list(APPEND viewer_sources src/qnamedpipe/qnamedpipe.cpp)
    if(APPLE)
        set(conf macos)
    elseif(QV_PORTABLE)
        set(conf linux-appimage)
    endif()
endif()
if(conf AND NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
    list(APPEND viewer_sources qtconf-${conf}.qrc)
endif()
if(QV_WITH_OPENGL)
    find_package(Qt6 REQUIRED COMPONENTS OpenGL OpenGLPrivate)
endif()

function(qv_viewer target)
    add_executable(${target} ${viewer_sources})
    set_target_properties(${target} PROPERTIES AUTOUIC_SEARCH_PATHS "${src};${src}/qactionmanager")
    target_include_directories(${target} PRIVATE src src/catalog src/widgets src/models src/folderview
        src/qfullscreenframe src/qlanguageselector src/qactionmanager)
    target_compile_definitions(${target} PRIVATE APP_VERSION="${PROJECT_VERSION}" APP_NAME="QuickViewer")
    # Keep application headers out of the PCH so edits rebuild only their users.
    target_precompile_headers(${target} PRIVATE <QtCore> <QtGui> <QtWidgets> <QtConcurrent>)
    target_link_libraries(${target} PRIVATE Qt6::SvgWidgets Qt6::Sql Qt6::Widgets
        easyexif resizehalf fileloader zimg QSVGNative)
    if(WIN32)
        target_include_directories(${target} PRIVATE "${assoc}")
        target_compile_definitions(${target} PRIVATE NOMINMAX)
        target_link_libraries(${target} PRIVATE Qt6::Network uuid)
    else()
        target_include_directories(${target} PRIVATE src/qnamedpipe)
    endif()
    if(QV_WITH_LUMINOR)
        target_compile_definitions(${target} PRIVATE QV_WITH_LUMINOR)
        target_link_libraries(${target} PRIVATE qluminor)
    endif()
    if(QV_WITH_OPENGL)
        target_link_libraries(${target} PRIVATE Qt6::OpenGL Qt6::OpenGLPrivate)
    else()
        target_compile_definitions(${target} PRIVATE QV_WITHOUT_OPENGL)
    endif()
    foreach(plugin qjxl qheif)
        if(TARGET ${plugin})
            add_dependencies(${target} ${plugin})
        endif()
    endforeach()
endfunction()

qv_viewer(QuickViewer)
set_target_properties(QuickViewer PROPERTIES WIN32_EXECUTABLE ON MACOSX_BUNDLE ON)
if(APPLE)
    set(FULL_VERSION "${PROJECT_VERSION}")
    set_target_properties(QuickViewer PROPERTIES MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist")
    target_sources(QuickViewer PRIVATE icons/quickviewer.icns)
    set_source_files_properties(icons/quickviewer.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()

if(WIN32)
    function(qv_version target number description copyright icon)
        string(REPLACE "." "," version "${number}")
        if(icon)
            set(kind VFT_APP)
            set(filename "${target}.exe")
            set(company "KATO Kanryu(k.kanryu@gmail.com)")
        else()
            set(kind VFT_DLL)
            get_target_property(filename ${target} OUTPUT_NAME)
            string(APPEND filename ".dll")
            set(company "Adobe")
        endif()
        configure_file(../cmake/Version.rc.in ${target}.rc @ONLY)
        target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/${target}.rc")
    endfunction()
    qv_version(QuickViewer "${PROJECT_VERSION}" "QuickViewer for folders/archives"
        "(C) 2017-2019 KATO Kanryu" "${CMAKE_CURRENT_SOURCE_DIR}/icons/appicon.ico")
    get_target_property(svg_version QSVGNative VERSION)
    qv_version(QSVGNative "${svg_version}" "svg-native-viewer" "(C) 2025 Adobe" "")

    add_executable(AssociateFilesWithQuickViewer WIN32 "${assoc}/main.cpp" "${assoc}/fileassocdialog.cpp"
        "${assoc}/resources.qrc" ${languages})
    target_include_directories(AssociateFilesWithQuickViewer PRIVATE src/qlanguageselector)
    target_compile_definitions(AssociateFilesWithQuickViewer PRIVATE EXECUTE_ON_UAC)
    target_link_libraries(AssociateFilesWithQuickViewer PRIVATE Qt6::Widgets imageformats ole32)
    qv_version(AssociateFilesWithQuickViewer 0.0.0 "Associate Files Tool for QuickViewer"
        "(C) 2017 KATO Kanryu" "${assoc}/app_icon2.ico")
    if(MSVC)
        target_link_options(AssociateFilesWithQuickViewer PRIVATE "/MANIFESTUAC:level='requireAdministrator' uiAccess='false'")
        if(DEFINED ENV{VCToolsRedistDir})
            file(TO_CMAKE_PATH "$ENV{VCToolsRedistDir}" redist)
            file(GLOB runtime "${redist}/x64/Microsoft.VC*.CRT/*.dll")
            if(CMAKE_BUILD_TYPE STREQUAL "Debug")
                file(GLOB debug_runtime "${redist}/debug_nonredist/x64/Microsoft.VC*.DebugCRT/*.dll")
                list(APPEND runtime ${debug_runtime})
            endif()
            qv_runtime(msvc_runtime "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}" ${runtime})
            add_dependencies(QuickViewer msvc_runtime)
            add_dependencies(AssociateFilesWithQuickViewer msvc_runtime)
        endif()
    else()
        target_sources(AssociateFilesWithQuickViewer PRIVATE "${assoc}/AssociateFilesWithQuickViewer.exe.manifest")
    endif()

    if(BUILD_TESTING)
        find_package(Qt6 REQUIRED COMPONENTS Test)
        qv_viewer(tst_viewer)
        target_sources(tst_viewer PRIVATE
            ../qvtest/tst_viewer.cpp ../qvtest/tst_viewer.h
            ../qvtest/viewer/catalog.cpp ../qvtest/viewer/comparison.cpp ../qvtest/viewer/decoding.cpp
            ../qvtest/viewer/files.cpp ../qvtest/viewer/filters.cpp ../qvtest/viewer/formats.cpp
            ../qvtest/viewer/interaction.cpp ../qvtest/viewer/navigation.cpp
            ../qvtest/viewer/profiles.cpp ../qvtest/viewer/rendering.cpp
            ../qvtest/viewer/workloads.cpp)
        target_include_directories(tst_viewer PRIVATE ../qvtest)
        target_compile_definitions(tst_viewer PRIVATE QV_VERIFY)
        option(QV_PROFILE_VIEWER "Measure viewer stages in a focused test driver" OFF)
        if(QV_PROFILE_VIEWER)
            target_compile_definitions(tst_viewer PRIVATE QV_PROFILE_VIEWER)
            target_sources(tst_viewer PRIVATE ../qvtest/viewer/profiling.cpp ../qvtest/viewer/displayprofile.cpp)
        endif()
        target_link_libraries(tst_viewer PRIVATE Qt6::Test psapi)
    endif()
endif()
