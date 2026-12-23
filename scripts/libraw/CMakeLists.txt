# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Ronny Krueger
# LibRaw comes without a CMake build; this makes the static library.
cmake_minimum_required(VERSION 3.21)
project(LibRaw LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
file(GLOB_RECURSE SRCS ${LIBRAW_SRC}/src/*.cpp)
list(FILTER SRCS EXCLUDE REGEX "_ph\\.cpp$")    # placeholders for cut-down builds
add_library(raw STATIC ${SRCS})
target_include_directories(raw PRIVATE ${LIBRAW_SRC})
target_compile_definitions(raw PRIVATE LIBRAW_NODLL USE_ZLIB USE_X3FTOOLS)
target_compile_options(raw PRIVATE -w)
install(TARGETS raw)
install(DIRECTORY ${LIBRAW_SRC}/libraw DESTINATION include)
install(FILES ${LIBRAW_SRC}/COPYRIGHT ${LIBRAW_SRC}/LICENSE.LGPL ${LIBRAW_SRC}/LICENSE.CDDL DESTINATION .)
