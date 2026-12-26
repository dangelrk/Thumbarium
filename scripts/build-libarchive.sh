#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Ronny Krueger
#
# Builds libarchive (RAR files, for comics) as a static library into
# deps/libarchive. Runs on macOS, Linux and in the Git Bash on Windows, needs
# CMake and Ninja.
set -e

VERSION=3.8.12
SHA256=eee4c0cd98fd69ca77fa1d8aaca8fc5ecbb93551f3f577ab4fa81cee86faa950

root=$(cd "$(dirname "$0")/.." && pwd)
case $root in *" "*) echo "Please use a folder without spaces, FFmpeg and Qt cannot be built in: $root" >&2; exit 1 ;; esac
case $(uname -s) in
MINGW*|MSYS*) root=$(cygpath -m "$root") ;;
Darwin) export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-$(sw_vers -productVersion | cut -d. -f1).0}" ;;
esac
deps=$root/deps
mkdir -p "$deps/src" "$deps/build"

sha256() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
tar=$deps/src/libarchive-$VERSION.tar.xz
if [ ! -f "$tar" ]; then		# the name is only given to a complete download
	curl -fL --retry 3 -o "$tar.part" "https://github.com/libarchive/libarchive/releases/download/v$VERSION/libarchive-$VERSION.tar.xz"
	mv "$tar.part" "$tar"
fi
[ "$(sha256 "$tar")" = "$SHA256" ] || { echo "wrong checksum, please delete it: $tar" >&2; exit 1; }

cd "$deps/build"
src=libarchive-$VERSION
rm -rf "$src" libarchive "$deps/libarchive"
tar xf "../src/libarchive-$VERSION.tar.xz"

# RAR needs none of the other libraries, and there are no programs
set --
[ -z "${MACOSX_DEPLOYMENT_TARGET:-}" ] || set -- "-DCMAKE_OSX_DEPLOYMENT_TARGET=$MACOSX_DEPLOYMENT_TARGET"
cmake -S "$src" -B libarchive -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$deps/libarchive" \
	-DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF \
	-DENABLE_WERROR=OFF -DENABLE_TEST=OFF -DENABLE_TAR=OFF -DENABLE_CPIO=OFF -DENABLE_CAT=OFF -DENABLE_UNZIP=OFF \
	-DENABLE_MBEDTLS=OFF -DENABLE_NETTLE=OFF -DENABLE_OPENSSL=OFF -DENABLE_CNG=OFF -DENABLE_LIBB2=OFF \
	-DENABLE_LZ4=OFF -DENABLE_LZO=OFF -DENABLE_LZMA=OFF -DENABLE_ZSTD=OFF -DENABLE_ZLIB=OFF -DENABLE_BZip2=OFF \
	-DENABLE_LIBXML2=OFF -DENABLE_EXPAT=OFF -DENABLE_WIN32_XMLLITE=OFF -DENABLE_PCREPOSIX=OFF -DENABLE_PCRE2POSIX=OFF \
	-DENABLE_ICONV=OFF -DENABLE_ACL=OFF -DENABLE_XATTR=OFF "$@"
cmake --build libarchive
cmake --install libarchive
cp "$src/COPYING" "$deps/libarchive/"
echo "$VERSION" > "$deps/libarchive/VERSION"
echo "libarchive $VERSION -> $deps/libarchive"
