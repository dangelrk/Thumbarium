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
case $root in *" "*) echo "Please use a folder without spaces, FFmpeg and Qt cannot be built in: $root" >&2; exit 1 ;; esac
case $(uname -s) in
MINGW*|MSYS*) root=$(cygpath -m "$root") ;;
Darwin) export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-$(sw_vers -productVersion | cut -d. -f1).0}" ;;
esac
deps=$root/deps
mkdir -p "$deps/src" "$deps/build"

sha256() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
fetch() {	# url file sha256
	if [ ! -f "$2" ]; then		# the name is only given to a complete download
		curl -fL --retry 3 -o "$2.part" "$1"
		mv "$2.part" "$2"
	fi
	[ "$(sha256 "$2")" = "$3" ] || { echo "wrong checksum, please delete it: $2" >&2; exit 1; }
}
unpack() {	# archive folder, in the current folder
	[ -d "$2" ] && return
	rm -rf "$2.tmp" && mkdir "$2.tmp"
	tar xf "$1" -C "$2.tmp"
	mv "$2.tmp/$2" "$2"
	rmdir "$2.tmp"
}
build() {	# source build prefix options...
	s=$1 b=$2 p=$3
	shift 3
	# said explicitly, CMake would keep the one of the first run
	[ -z "${MACOSX_DEPLOYMENT_TARGET:-}" ] || set -- "$@" "-DCMAKE_OSX_DEPLOYMENT_TARGET=$MACOSX_DEPLOYMENT_TARGET"
	cmake -S "$s" -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$p" \
		-DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_POSITION_INDEPENDENT_CODE=ON "$@"
	cmake --build "$b"
	cmake --install "$b"
}

fetch "https://www.libraw.org/data/LibRaw-$LIBRAW_VERSION.tar.gz" "$deps/src/LibRaw-$LIBRAW_VERSION.tar.gz" $LIBRAW_SHA256
fetch "https://github.com/Exiv2/exiv2/archive/refs/tags/v$EXIV2_VERSION.tar.gz" "$deps/src/exiv2-$EXIV2_VERSION.tar.gz" $EXIV2_SHA256
cd "$deps/build"
unpack "../src/LibRaw-$LIBRAW_VERSION.tar.gz" "LibRaw-$LIBRAW_VERSION"
unpack "../src/exiv2-$EXIV2_VERSION.tar.gz" "exiv2-$EXIV2_VERSION"

build "$root/scripts/libraw" libraw "$deps/libraw" -DLIBRAW_SRC="$deps/build/LibRaw-$LIBRAW_VERSION"

# Reads metadata from memory only: no files, no network, no XMP
build "exiv2-$EXIV2_VERSION" exiv2 "$deps/exiv2" -DBUILD_SHARED_LIBS=OFF \
	-DEXIV2_ENABLE_XMP=OFF -DEXIV2_ENABLE_PNG=OFF -DEXIV2_ENABLE_NLS=OFF \
	-DEXIV2_ENABLE_BMFF=ON -DEXIV2_ENABLE_BROTLI=OFF -DEXIV2_ENABLE_VIDEO=OFF \
	-DEXIV2_ENABLE_INIH=OFF -DEXIV2_ENABLE_WEBREADY=OFF -DEXIV2_ENABLE_CURL=OFF \
	-DEXIV2_ENABLE_FILESYSTEM_ACCESS=OFF -DEXIV2_BUILD_EXIV2_COMMAND=OFF \
	-DEXIV2_BUILD_SAMPLES=OFF
cp "exiv2-$EXIV2_VERSION/COPYING" "$deps/exiv2/"
echo "$LIBRAW_VERSION" > "$deps/libraw/VERSION"
echo "$EXIV2_VERSION" > "$deps/exiv2/VERSION"
echo "LibRaw $LIBRAW_VERSION, Exiv2 $EXIV2_VERSION -> $deps"
