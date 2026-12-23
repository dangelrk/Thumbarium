#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Ronny Krueger
#
# Builds the FFmpeg libraries Thumbarium needs into deps/ffmpeg: decoding only,
# static, no network, no external libraries, LGPL (neither --enable-gpl nor
# --enable-nonfree). Runs on macOS, Linux and in the Git Bash on Windows
# (MinGW and Python not needed beyond what docs/BUILD.md lists).
set -e

VERSION=9.0.3
SHA256=ca9648b3add91f598ae8fecdddc18d8e58adc210efff22fd14a3ed39664aa7da
NASM_VERSION=2.16.03
NASM_SHA256=3ee4782247bcb874378d02f7eab4e294a84d3d15f3f6ee2de2f47a46aa7226e6

root=$(cd "$(dirname "$0")/.." && pwd)
deps=$root/deps
mkdir -p "$deps/src" "$deps/build"

sha256() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
fetch() {	# url file sha256
	[ -f "$2" ] || curl -fL --retry 3 -o "$2" "$1"
	[ "$(sha256 "$2")" = "$3" ] || { echo "wrong checksum: $2" >&2; exit 1; }
}

tar=$deps/src/ffmpeg-$VERSION.tar.xz
fetch "https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz" "$tar" $SHA256
src=$deps/build/ffmpeg-$VERSION
[ -f "$src/configure" ] || tar xJf "$tar" -C "$deps/build"

make=make
extra=
case $(uname -s) in
MINGW*|MSYS*)
	make="mingw32-make SHELL=sh"
	extra="--target-os=mingw64 --arch=x86_64 --cc=gcc --disable-w32threads --enable-pthreads"
	src=$(cygpath -m "$src")
	deps=$(cygpath -m "$deps")
	if ! command -v nasm >/dev/null; then
		fetch "https://www.nasm.us/pub/nasm/releasebuilds/$NASM_VERSION/win64/nasm-$NASM_VERSION-win64.zip" "$deps/src/nasm.zip" $NASM_SHA256
		unzip -qo "$deps/src/nasm.zip" -d "$deps/build"
		PATH=$(cygpath -u "$deps")/build/nasm-$NASM_VERSION:$PATH
	fi
	jobs=$NUMBER_OF_PROCESSORS ;;
Darwin)
	extra="--extra-cflags=-mmacosx-version-min=${MACOSX_DEPLOYMENT_TARGET:-13.0}"
	jobs=$(sysctl -n hw.ncpu) ;;
*)
	jobs=$(nproc) ;;
esac

cd "$src"
./configure --prefix="$deps/ffmpeg" $extra \
	--enable-static --disable-shared --enable-pic \
	--disable-autodetect --enable-zlib \
	--disable-programs --disable-doc --disable-network \
	--disable-avdevice --disable-avfilter --disable-swresample \
	--disable-encoders --disable-muxers --disable-protocols \
	--disable-devices --disable-filters --disable-hwaccels \
	--disable-debug
$make -j"$jobs"
$make install
cp COPYING.LGPLv2.1 "$deps/ffmpeg/"
echo "FFmpeg $VERSION -> $deps/ffmpeg"
