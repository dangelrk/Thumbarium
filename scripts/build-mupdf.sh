#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Ronny Krueger
#
# Builds MuPDF (first page of PDF files) as static libraries into deps/mupdf:
# PDF only, no JavaScript, no network, no programs. Runs on macOS, Linux and in
# the Git Bash on Windows.
set -e

VERSION=1.28.7
SHA256=4052527c5064dc15033f8c2d842665afd409be520c9f52945ef703e5dec9d3ea

root=$(cd "$(dirname "$0")/.." && pwd)
case $root in *" "*) echo "Please use a folder without spaces, FFmpeg and Qt cannot be built in: $root" >&2; exit 1 ;; esac
make=make
case $(uname -s) in
MINGW*|MSYS*)
	root=$(cygpath -m "$root")
	make="mingw32-make SHELL=sh CC=gcc CXX=g++"
	jobs=$NUMBER_OF_PROCESSORS ;;
Darwin)
	export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-$(sw_vers -productVersion | cut -d. -f1).0}"
	jobs=$(sysctl -n hw.ncpu) ;;
*)
	jobs=$(nproc) ;;
esac
deps=$root/deps
mkdir -p "$deps/src" "$deps/build"

sha256() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
tar=$deps/src/mupdf-$VERSION-source.tar.gz
if [ ! -f "$tar" ]; then		# the name is only given to a complete download
	curl -fL --retry 3 -o "$tar.part" "https://mupdf.com/downloads/archive/mupdf-$VERSION-source.tar.gz"
	mv "$tar.part" "$tar"
fi
[ "$(sha256 "$tar")" = "$SHA256" ] || { echo "wrong checksum, please delete it: $tar" >&2; exit 1; }

cd "$deps/build"
src=mupdf-$VERSION-source
rm -rf "$src"		# its Makefile does not notice other options
tar xf "../src/mupdf-$VERSION-source.tar.gz"
cd "$src"

# Fonts: the 14 every PDF may expect and one for Chinese, Japanese and Korean;
# without "tofu" fonts for all scripts of the world would come along
$make -j"$jobs" libs build=release OUT=build/thumbarium \
	html=no xps=no svg=no extract=no mujs=no tofu=yes tofu_cjk_ext=yes \
	HAVE_X11=no HAVE_GLUT=no HAVE_CURL=no HAVE_LIBCRYPTO=no USE_SYSTEM_ZLIB=yes \
	XCFLAGS="-fPIC -w -DFZ_ENABLE_CBZ=0 -DFZ_ENABLE_IMG=0 -DFZ_ENABLE_OCR_OUTPUT=0 -DFZ_ENABLE_ODT_OUTPUT=0 -DFZ_ENABLE_HYPHEN=0"

rm -rf "$deps/mupdf"
mkdir -p "$deps/mupdf/lib"
cp build/thumbarium/libmupdf.a build/thumbarium/libmupdf-third.a "$deps/mupdf/lib/"
cp -R include "$deps/mupdf/"
cp COPYING "$deps/mupdf/"
# what MuPDF contains of others, for the packages
l=$deps/mupdf/licenses
mkdir -p "$l"
cp COPYING "$l/MuPDF-COPYING.txt"
cp thirdparty/freetype/LICENSE.TXT "$l/FreeType-LICENSE.txt"
cp thirdparty/freetype/docs/FTL.TXT "$l/FreeType-FTL.txt"
cp thirdparty/jbig2dec/LICENSE "$l/jbig2dec-LICENSE.txt"
cp thirdparty/lcms2/LICENSE "$l/lcms2-LICENSE.txt"
cp thirdparty/libjpeg/README "$l/libjpeg-README.txt"
cp thirdparty/openjpeg/LICENSE "$l/OpenJPEG-LICENSE.txt"
cp thirdparty/brotli/LICENSE "$l/Brotli-LICENSE.txt"
cp resources/fonts/urw/OFL.txt "$l/URW-fonts-OFL.txt"
cp resources/fonts/droid/NOTICE "$l/Droid-font-NOTICE.txt"
echo "MuPDF $VERSION -> $deps/mupdf"
