#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Ronny Krueger
#
# Builds LibRaw (RAW photos) and Exiv2 (date, camera, position) as static
# libraries into deps/libraw and deps/exiv2. Runs on macOS, Linux and in the
# Git Bash on Windows, needs CMake and Ninja.
set -e

LIBRAW_VERSION=0.22.3
LIBRAW_SHA256=789f3c33466210a1a0907f747a97c715d21bbf4af712f257fcbbd90111b227e4
EXIV2_VERSION=0.28.9
EXIV2_SHA256=700b76b97695b2fab4ef8c79619c68ae57d09e0c130724791cafbd39e0eb4aef

root=$(cd "$(dirname "$0")/.." && pwd)
case $(uname -s) in
MINGW*|MSYS*) root=$(cygpath -m "$root") ;;
Darwin) export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-13.0}" ;;
esac
deps=$root/deps
mkdir -p "$deps/src" "$deps/build"

sha256() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
fetch() {	# url file sha256
	[ -f "$2" ] || curl -fL --retry 3 -o "$2" "$1"
	[ "$(sha256 "$2")" = "$3" ] || { echo "wrong checksum: $2" >&2; exit 1; }
}
build() {	# source build prefix options...
	s=$1 b=$2 p=$3
	shift 3
	cmake -S "$s" -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$p" \
		-DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_POSITION_INDEPENDENT_CODE=ON "$@"
	cmake --build "$b"
	cmake --install "$b"
}

fetch "https://www.libraw.org/data/LibRaw-$LIBRAW_VERSION.tar.gz" "$deps/src/LibRaw-$LIBRAW_VERSION.tar.gz" $LIBRAW_SHA256
fetch "https://github.com/Exiv2/exiv2/archive/refs/tags/v$EXIV2_VERSION.tar.gz" "$deps/src/exiv2-$EXIV2_VERSION.tar.gz" $EXIV2_SHA256
cd "$deps/build"
[ -f "LibRaw-$LIBRAW_VERSION/README.md" ] || tar xzf "../src/LibRaw-$LIBRAW_VERSION.tar.gz"
[ -f "exiv2-$EXIV2_VERSION/README.md" ] || tar xzf "../src/exiv2-$EXIV2_VERSION.tar.gz"

build "$root/scripts/libraw" libraw "$deps/libraw" -DLIBRAW_SRC="$deps/build/LibRaw-$LIBRAW_VERSION"

# Reads metadata from memory only: no files, no network, no XMP
build "exiv2-$EXIV2_VERSION" exiv2 "$deps/exiv2" -DBUILD_SHARED_LIBS=OFF \
	-DEXIV2_ENABLE_XMP=OFF -DEXIV2_ENABLE_PNG=OFF -DEXIV2_ENABLE_NLS=OFF \
	-DEXIV2_ENABLE_BMFF=ON -DEXIV2_ENABLE_BROTLI=OFF -DEXIV2_ENABLE_VIDEO=OFF \
	-DEXIV2_ENABLE_INIH=OFF -DEXIV2_ENABLE_WEBREADY=OFF -DEXIV2_ENABLE_CURL=OFF \
	-DEXIV2_ENABLE_FILESYSTEM_ACCESS=OFF -DEXIV2_BUILD_EXIV2_COMMAND=OFF \
	-DEXIV2_BUILD_SAMPLES=OFF
cp "exiv2-$EXIV2_VERSION/COPYING" "$deps/exiv2/"
echo "LibRaw $LIBRAW_VERSION, Exiv2 $EXIV2_VERSION -> $deps"
