# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Ronny Krueger
# Thumbarium - offline catalogue for photos and films. See docs/BUILD.md.
cmake_minimum_required(VERSION 3.21)
project(Thumbarium VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES arm64)   # Apple Silicon only
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Sql Svg)

# Everything except main(), so that the tests can link it
file(GLOB THUMBARIUM_SRCS CONFIGURE_DEPENDS
    src/core/*.cpp src/core/*.h
    src/media/*.cpp src/media/*.h
    src/ui/*.cpp src/ui/*.h src/ui/*.ui)
list(REMOVE_ITEM THUMBARIUM_SRCS ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/main.cpp)
add_library(thumbarium_lib STATIC ${THUMBARIUM_SRCS})
target_include_directories(thumbarium_lib PUBLIC src/core src/media src/ui
    ${CMAKE_CURRENT_BINARY_DIR}/thumbarium_lib_autogen/include)   # ui_*.h
target_link_libraries(thumbarium_lib PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Sql Qt6::Svg)
target_compile_definitions(thumbarium_lib PUBLIC THUMBARIUM_VERSION="${PROJECT_VERSION}")
target_compile_options(thumbarium_lib PRIVATE -Wall -Wextra)

add_executable(thumbarium WIN32 MACOSX_BUNDLE src/ui/main.cpp icons/icons.qrc)
target_link_libraries(thumbarium PRIVATE thumbarium_lib)
set_target_properties(thumbarium PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME Thumbarium
    MACOSX_BUNDLE_GUI_IDENTIFIER de.planet-rk.thumbarium
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
