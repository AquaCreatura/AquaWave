cmake_minimum_required(VERSION 3.16)

# ---------------------------------------------------------------------------
# AquaWave - CMake build (Qt 5.14.2 / MSVC v143 / Intel oneAPI IPP+TBB)
#
# This is an IDE-agnostic, reproducible alternative to AquaWave.vcxproj:
# it drives moc/uic/rcc through CMake's AUTOMOC/AUTOUIC/AUTORCC instead of
# Qt VS Tools, so it works from Visual Studio, Qt Creator and CI alike.
#
# Configure example (from a "x64 Native Tools" prompt):
#   cmake -S . -B build -G "Visual Studio 17 2022" -A x64 ^
#       -DQTDIR="C:/Qt/Qt5.14.2/5.14.2/msvc2017_64" ^
#       -DONEAPI_ROOT="C:/Program Files (x86)/Intel/oneAPI"
#   cmake --build build --config Debug
# ---------------------------------------------------------------------------

project(AquaWave LANGUAGES CXX)

# The code uses C++20 library features (std::bit_ceil / std::countr_zero from
# <bit>), matching the .vcxproj's stdcpplatest. C++17 (the previous value) breaks
# the CMake / GitHub Actions build with "bit_ceil is not a member of std".
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# ---- Qt -------------------------------------------------------------------
if(NOT QTDIR AND DEFINED ENV{QTDIR})
    set(QTDIR "$ENV{QTDIR}")
endif()
if(QTDIR)
    list(APPEND CMAKE_PREFIX_PATH "${QTDIR}")
endif()
find_package(Qt5 COMPONENTS Core Gui Widgets Multimedia MultimediaWidgets REQUIRED)

# ---- Intel oneAPI (IPP + TBB + OpenMP) ------------------------------------
if(NOT ONEAPI_ROOT)
    set(ONEAPI_ROOT "C:/Program Files (x86)/Intel/oneAPI" CACHE PATH "Intel oneAPI root")
endif()
set(IPP_DIR     "${ONEAPI_ROOT}/ipp/latest")
set(TBB_DIR     "${ONEAPI_ROOT}/tbb/latest")
set(COMPILER_DIR "${ONEAPI_ROOT}/compiler/latest")

# ---- QWindowKit (submodule) -----------------------------------------------
set(QWINDOWKIT_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(QWINDOWKIT_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/qwindowkit)

# ---- Sources --------------------------------------------------------------
file(GLOB_RECURSE AQUA_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/sources/*.cpp"
    "${CMAKE_SOURCE_DIR}/ConsoleProcessing/*.cpp")
file(GLOB_RECURSE AQUA_HEADERS CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/sources/*.h"
    "${CMAKE_SOURCE_DIR}/ConsoleProcessing/*.h")

set(AQUA_RESOURCES
    "${CMAKE_SOURCE_DIR}/AquaWave.qrc"
    "${CMAKE_SOURCE_DIR}/sources/GUI/buttons.qrc")

add_executable(AquaWave WIN32
    main.cpp
    AquaWave.cpp
    ${AQUA_SOURCES}
    ${AQUA_HEADERS}
    ${AQUA_RESOURCES})

# .ui files live next to their classes; teach AUTOUIC where to find them.
set_target_properties(AquaWave PROPERTIES AUTOUIC_SEARCH_PATHS
    "${CMAKE_SOURCE_DIR};${CMAKE_SOURCE_DIR}/sources;${CMAKE_SOURCE_DIR}/sources/Arks/Demodulation/window;${CMAKE_SOURCE_DIR}/sources/Arks/File Source/window;${CMAKE_SOURCE_DIR}/sources/Arks/Scope Analyzer/window;${CMAKE_SOURCE_DIR}/sources/Arks/SelectionWriter/window;${CMAKE_SOURCE_DIR}/sources/Arks/Spectral Viewer/Window;${CMAKE_SOURCE_DIR}/sources/Scheme/Window")

target_include_directories(AquaWave PRIVATE
    "${CMAKE_SOURCE_DIR}/sources"
    "${CMAKE_SOURCE_DIR}/sources/Arks"
    "${CMAKE_SOURCE_DIR}/sources/Arks/Interfaces"
    "${CMAKE_SOURCE_DIR}/ConsoleProcessing"
    "${CMAKE_SOURCE_DIR}/third_party/qwindowkit"
    "${CMAKE_SOURCE_DIR}/third_party/qwindowkit/src"
    "${CMAKE_SOURCE_DIR}/third_party/qwindowkit/src/core"
    "${CMAKE_SOURCE_DIR}/third_party/qwindowkit/src/widgets")

# Intel IPP/TBB headers are added compiler-only (via /I), NOT through
# target_include_directories: Qt 5.14's moc cannot parse TBB's typed enums, but
# it simply skips includes it cannot resolve. Keeping IPP/TBB off moc's include
# path (exactly as the working .vcxproj QtMoc does) avoids the AUTOMOC error.

target_compile_definitions(AquaWave PRIVATE
    UNICODE _UNICODE WIN32 WIN64 QT_DLL
    QT_CORE_LIB QT_GUI_LIB QT_WIDGETS_LIB QT_MULTIMEDIA_LIB QT_MULTIMEDIAWIDGETS_LIB
    USE_QWINDOWKIT)

if(MSVC)
    target_compile_options(AquaWave PRIVATE /utf-8 /MP
        "/I${IPP_DIR}/include"
        "/I${IPP_DIR}/include/ipp"
        "/I${TBB_DIR}/include")
endif()

# ---- Link -----------------------------------------------------------------
# Locate the Intel oneAPI import libraries by name rather than assuming a fixed
# directory: the layout differs across oneAPI versions. On some releases tbb12.lib
# sits directly in tbb/latest/lib, on others in tbb/latest/lib/intel64/vc14, and the
# OpenMP runtime can be under compiler/latest/lib/x64. find_library probes the base
# dir plus these suffixes and, with REQUIRED, fails configure with a clear message
# if a library is genuinely absent (better than an opaque link error later).
find_library(AQUA_IPPS_LIB    NAMES ippsmt     PATHS "${IPP_DIR}/lib"      REQUIRED NO_DEFAULT_PATH)
find_library(AQUA_IPPCORE_LIB NAMES ippcoremt  PATHS "${IPP_DIR}/lib"      REQUIRED NO_DEFAULT_PATH)
find_library(AQUA_IPPVM_LIB   NAMES ippvmmt    PATHS "${IPP_DIR}/lib"      REQUIRED NO_DEFAULT_PATH)
find_library(AQUA_TBB_LIB     NAMES tbb12      PATHS "${TBB_DIR}/lib"
    PATH_SUFFIXES intel64/vc14                                             REQUIRED NO_DEFAULT_PATH)
find_library(AQUA_OMP_LIB     NAMES libiomp5md PATHS "${COMPILER_DIR}/lib"
    PATH_SUFFIXES x64                                                      REQUIRED NO_DEFAULT_PATH)

# Link by NAME and put the discovered directories on the linker search path. This
# matters for oneTBB: its tbb12.lib is a stub that, in a Debug build, emits a
# "#pragma comment(lib, "tbb12_debug.lib")" directive, so the linker must be able
# to find tbb12_debug.lib in the same folder. Hard-coding an absolute path to
# tbb12.lib (without the folder on LIBPATH) breaks that auto-link with LNK1104.
get_filename_component(AQUA_IPP_LIBDIR     "${AQUA_IPPS_LIB}"    DIRECTORY)
get_filename_component(AQUA_TBB_LIBDIR    "${AQUA_TBB_LIB}"      DIRECTORY)
get_filename_component(AQUA_COMPILER_LIBDIR "${AQUA_OMP_LIB}"    DIRECTORY)

target_link_directories(AquaWave PRIVATE
    "${AQUA_IPP_LIBDIR}"
    "${AQUA_TBB_LIBDIR}"
    "${AQUA_COMPILER_LIBDIR}")

target_link_libraries(AquaWave PRIVATE
    Qt5::Core Qt5::Gui Qt5::Widgets Qt5::Multimedia Qt5::MultimediaWidgets
    QWKCore QWKWidgets
    # Intel IPP (static, multithreaded) + TBB + OpenMP runtime
    ippsmt ippcoremt ippvmmt
    tbb12
    libiomp5md)

set_target_properties(AquaWave PROPERTIES WIN32_EXECUTABLE TRUE)
