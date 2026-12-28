# Initial cache for an out-of-tree libjxl build on Windows, Linux or macOS.
# Retain the shared ABI, JPEG reconstruction, boxes and CPU dispatch.
set(BUILD_SHARED_LIBS ON CACHE BOOL "")
set(BUILD_TESTING OFF CACHE BOOL "")
set(JPEGXL_ENABLE_SKCMS ON CACHE BOOL "")
foreach(component TOOLS DOXYGEN MANPAGES BENCHMARK EXAMPLES JNI SJPEG OPENEXR VIEWERS PLUGINS)
    set(JPEGXL_ENABLE_${component} OFF CACHE BOOL "")
endforeach()
