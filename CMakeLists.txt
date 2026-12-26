# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Ronny Krueger
# Thumbarium - offline media catalogue. See docs/BUILD.md.
cmake_minimum_required(VERSION 3.21)
if(CMAKE_CURRENT_SOURCE_DIR MATCHES " ")
    message(FATAL_ERROR "Please use a folder without spaces, Qt's translation tools cannot handle them")
endif()
# Apple Silicon only; must be known before project(), ignored elsewhere
set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "")
# The oldest macOS is the one of the building computer, the same as in scripts/;
# set MACOSX_DEPLOYMENT_TARGET for another one
if(CMAKE_HOST_APPLE AND NOT DEFINED ENV{MACOSX_DEPLOYMENT_TARGET})
    execute_process(COMMAND sw_vers -productVersion OUTPUT_VARIABLE macos OUTPUT_STRIP_TRAILING_WHITESPACE)
    string(REGEX REPLACE "\\..*" ".0" macos "${macos}")
    set(CMAKE_OSX_DEPLOYMENT_TARGET ${macos} CACHE STRING "oldest macOS")
endif()
project(Thumbarium VERSION 0.4 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Sql Svg LinguistTools)

# Everything except main(), so that the tests can link it
file(GLOB THUMBARIUM_SRCS CONFIGURE_DEPENDS
    src/core/*.cpp src/core/*.h
    src/media/*.cpp src/media/*.h
    src/ui/*.cpp src/ui/*.h src/ui/*.ui)
list(REMOVE_ITEM THUMBARIUM_SRCS ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/main.cpp)
add_library(thumbarium_lib STATIC ${THUMBARIUM_SRCS} thirdparty/monocypher/monocypher.c)
target_include_directories(thumbarium_lib PUBLIC src/core src/media src/ui
    ${CMAKE_CURRENT_BINARY_DIR}/thumbarium_lib_autogen/include)   # ui_*.h
target_link_libraries(thumbarium_lib PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Sql Qt6::Svg)

# FFmpeg: static LGPL build made by scripts/build-ffmpeg.sh
set(FFMPEG_DIR ${CMAKE_CURRENT_SOURCE_DIR}/deps/ffmpeg CACHE PATH "FFmpeg made by scripts/build-ffmpeg.sh")
if(NOT EXISTS ${FFMPEG_DIR}/include/libavcodec/avcodec.h)
    message(FATAL_ERROR "FFmpeg not found in ${FFMPEG_DIR}, please run scripts/build-ffmpeg.sh first")
endif()
foreach(lib libraw/lib/libraw.a exiv2/lib/libexiv2.a)
    if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/deps/${lib})
        message(FATAL_ERROR "deps/${lib} not found, please run scripts/build-photolibs.sh first")
    endif()
endforeach()
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/deps/mupdf/lib/libmupdf.a)
    message(FATAL_ERROR "deps/mupdf not found, please run scripts/build-mupdf.sh first")
endif()
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/deps/libarchive/lib/libarchive.a)
    message(FATAL_ERROR "deps/libarchive not found, please run scripts/build-libarchive.sh first")
endif()
# made with an older script? Those from before these files existed are not checked.
foreach(part "ffmpeg ffmpeg VERSION" "libraw photolibs LIBRAW_VERSION" "exiv2 photolibs EXIV2_VERSION" "mupdf mupdf VERSION" "libarchive libarchive VERSION")
    separate_arguments(part)
    list(GET part 0 lib)
    list(GET part 1 script)
    list(GET part 2 name)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/deps/${lib}/VERSION)
        file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/deps/${lib}/VERSION made LIMIT_COUNT 1)
        file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/scripts/build-${script}.sh wanted REGEX "^${name}=" LIMIT_COUNT 1)
        string(REPLACE "${name}=" "" wanted "${wanted}")
        if(NOT made STREQUAL wanted)
            message(WARNING "deps/${lib} is version ${made} instead of ${wanted}, please run scripts/build-${script}.sh again")
        endif()
    endif()
endforeach()
find_package(Threads REQUIRED)
target_include_directories(thumbarium_lib SYSTEM PRIVATE thirdparty/monocypher deps/libraw/include deps/exiv2/include deps/mupdf/include deps/libarchive/include)
target_compile_definitions(thumbarium_lib PRIVATE LIBRAW_NODLL LIBARCHIVE_STATIC)
target_link_libraries(thumbarium_lib PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/deps/libraw/lib/libraw.a ${CMAKE_CURRENT_SOURCE_DIR}/deps/exiv2/lib/libexiv2.a
    ${CMAKE_CURRENT_SOURCE_DIR}/deps/mupdf/lib/libmupdf.a ${CMAKE_CURRENT_SOURCE_DIR}/deps/mupdf/lib/libmupdf-third.a
    ${CMAKE_CURRENT_SOURCE_DIR}/deps/libarchive/lib/libarchive.a)
target_include_directories(thumbarium_lib SYSTEM PRIVATE ${FFMPEG_DIR}/include)
target_link_libraries(thumbarium_lib PRIVATE
    ${FFMPEG_DIR}/lib/libavformat.a ${FFMPEG_DIR}/lib/libavcodec.a
    ${FFMPEG_DIR}/lib/libswscale.a ${FFMPEG_DIR}/lib/libavutil.a
    ${FFMPEG_DIR}/../dav1d/lib/libdav1d.a
    z Threads::Threads)
if(WIN32)
    target_link_libraries(thumbarium_lib PRIVATE bcrypt ws2_32 psapi)
elseif(APPLE)
    target_link_libraries(thumbarium_lib PRIVATE "-framework CoreFoundation" "-framework IOKit" iconv)
else()
    target_link_libraries(thumbarium_lib PRIVATE m)
    # nothing in these libraries may replace what Qt uses
    target_link_options(thumbarium_lib INTERFACE LINKER:--exclude-libs,ALL)
endif()
target_compile_definitions(thumbarium_lib PUBLIC THUMBARIUM_VERSION="${PROJECT_VERSION}")
target_compile_options(thumbarium_lib PRIVATE -Wall -Wextra)

add_executable(thumbarium WIN32 MACOSX_BUNDLE src/ui/main.cpp icons/icons.qrc)
target_link_libraries(thumbarium PRIVATE thumbarium_lib)
# time of compiling for the About dialog, renewed whenever the program changes
add_custom_command(OUTPUT buildtime.cpp
    COMMAND ${CMAKE_COMMAND} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/buildtime.cpp -P ${CMAKE_CURRENT_SOURCE_DIR}/scripts/buildtime.cmake
    DEPENDS thumbarium_lib $<TARGET_FILE:thumbarium_lib> CMakeLists.txt src/ui/main.cpp icons/icons.qrc
        i18n/thumbarium_de.ts i18n/thumbarium_en.ts scripts/buildtime.cmake
    VERBATIM)
target_sources(thumbarium PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/buildtime.cpp)
if(WIN32)
    # icon and version of the .exe
    if(NOT PROJECT_VERSION_PATCH)
        set(PROJECT_VERSION_PATCH 0)
    endif()
    configure_file(install/windows/thumbarium.rc.in ${CMAKE_CURRENT_BINARY_DIR}/thumbarium.rc @ONLY)
    target_sources(thumbarium PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/thumbarium.rc)
endif()
if(APPLE)
    target_sources(thumbarium PRIVATE icons/thumbarium.icns)
    set_source_files_properties(icons/thumbarium.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()
qt_add_translations(thumbarium
    TS_FILES i18n/thumbarium_de.ts i18n/thumbarium_en.ts
    RESOURCE_PREFIX /i18n
    LUPDATE_OPTIONS -no-obsolete -locations none)
set_target_properties(thumbarium PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/install/macos/Info.plist.in
    MACOSX_BUNDLE_BUNDLE_NAME Thumbarium
    MACOSX_BUNDLE_ICON_FILE thumbarium.icns
    MACOSX_BUNDLE_COPYRIGHT "Copyright (C) 2015-2026 Ronny Krueger"
    MACOSX_BUNDLE_GUI_IDENTIFIER de.planet-rk.thumbarium
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
