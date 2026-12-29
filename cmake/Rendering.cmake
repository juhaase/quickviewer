add_library(resizehalf STATIC ResizeHalf/ResizeHalf/ResizeHalf.cpp)
target_include_directories(resizehalf PUBLIC ResizeHalf/ResizeHalf)

# Patch only a build copy, also when the source export has no .git directory.
set(exif "${PROJECT_SOURCE_DIR}/easyexif/easyexif/exif.cpp")
set(patch "${PROJECT_SOURCE_DIR}/easyexif/signed-rationals.patch")
add_custom_command(OUTPUT exif-signed.cpp
    COMMAND "${CMAKE_COMMAND}" -E copy "${exif}" exif-signed.tmp
    COMMAND Git::Git --git-dir=. --work-tree=. apply --no-index --ignore-space-change "${patch}"
    COMMAND "${CMAKE_COMMAND}" -E rename exif-signed.tmp exif-signed.cpp
    DEPENDS "${exif}" "${patch}" VERBATIM)
add_library(easyexif STATIC exif-signed.cpp)
target_include_directories(easyexif PUBLIC easyexif/easyexif)

set(svg qsvgrenderer/svg-native-viewer/svgnative)
add_library(QSVGNative SHARED
    ${svg}/src/SVGDocumentImpl.cpp ${svg}/src/SVGDocument.cpp
    ${svg}/src/Rect.cpp ${svg}/src/Interval.cpp ${svg}/src/SVGNativeCWrapper.cpp
    ${svg}/src/SVGParserArcToCurve.cpp ${svg}/src/SVGStringParser.cpp
    ${svg}/src/ports/qt/QSVGRenderer.cpp ${svg}/src/ports/qt/QXMLParser.cpp)
target_compile_definitions(QSVGNative PRIVATE BUILDING_DLL)
target_include_directories(QSVGNative PUBLIC ${svg}/include)
target_link_libraries(QSVGNative PRIVATE Qt6::Widgets)
set_target_properties(QSVGNative PROPERTIES VERSION 0.9.0 SOVERSION 0)
if(WIN32)
    set_target_properties(QSVGNative PROPERTIES OUTPUT_NAME QSVGNative0)
endif()
if(MSVC)
    target_compile_options(QSVGNative PRIVATE /Zp8 /we4302 /wd4290 /wd4335 /wd4355 /wd4814 /wd4091 /Zc:sizedDealloc-)
endif()

# Keep the vendored rendering libraries on their tested language mode.
set_target_properties(easyexif QSVGNative resizehalf PROPERTIES CXX_STANDARD 17)

add_subdirectory(zimg)
if(QV_WITH_LUMINOR)
    add_library(qluminor STATIC luminor/qluminor.cpp)
    target_include_directories(qluminor PUBLIC luminor)
    target_link_libraries(qluminor PRIVATE Qt6::Gui)
    if(WIN32)
        set(filters "${deps}/luminor")
        if(NOT EXISTS "${filters}/Halide.txt")
            message(FATAL_ERROR "Generate the Windows filters with scripts/build-luminor.ps1 first.")
        endif()
        target_include_directories(qluminor PRIVATE "${filters}")
        target_link_libraries(qluminor PRIVATE "${filters}/luminor.lib" "${filters}/luminor_rgba.lib" "${filters}/halide_runtime.lib")
        qv_runtime(filter_notice "${CMAKE_ARCHIVE_OUTPUT_DIRECTORY}" "${filters}/Halide.txt")
        add_dependencies(qluminor filter_notice)
    else()
        if(APPLE)
            set(system macos)
        else()
            set(system linux)
        endif()
        set(filters "${PROJECT_SOURCE_DIR}/luminor/luminor-${system}-x64")
        target_include_directories(qluminor PRIVATE "${filters}" luminor/luminor)
        target_link_libraries(qluminor PRIVATE "${filters}/luminor.o" "${filters}/luminor_rgba.o"
            "${filters}/halide_runtime.a" ${CMAKE_DL_LIBS})
    endif()
endif()
