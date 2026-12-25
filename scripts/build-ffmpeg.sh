#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Ronny Krueger
#
# Builds the FFmpeg libraries Thumbarium needs into deps/ffmpeg: decoding only,
# static, no network, LGPL (neither --enable-gpl nor
# --enable-nonfree). Runs on macOS, Linux and in the Git Bash on Windows
# (see docs/BUILD.md for the tools). dav1d (AV1 films, AVIF photos) is the only
# external library, because FFmpeg has no AV1 decoder of its own.
set -e

VERSION=9.0.3
SHA256=ca9648b3add91f598ae8fecdddc18d8e58adc210efff22fd14a3ed39664aa7da
DAV1D_VERSION=1.5.5
DAV1D_SHA256=ca96b1d0ba3f01f55de7231d775892b64994ba061aaeeaaa4f662a390b3abf9e
MESON_VERSION=1.13.1
MESON_SHA256=5d9174368bcbd90902a8283311ac28f8d8a4aca7e0a01a8da4d547917add3cf2
NASM_VERSION=2.16.03
NASM_SHA256=3ee4782247bcb874378d02f7eab4e294a84d3d15f3f6ee2de2f47a46aa7226e6

root=$(cd "$(dirname "$0")/.." && pwd)
case $root in *" "*) echo "Please use a folder without spaces, FFmpeg and Qt cannot be built in: $root" >&2; exit 1 ;; esac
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

tar=$deps/src/ffmpeg-$VERSION.tar.xz
fetch "https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz" "$tar" $SHA256
src=$deps/build/ffmpeg-$VERSION
(cd "$deps/build" && unpack "$tar" "ffmpeg-$VERSION")

if [ "$(uname -s)" = Darwin ]; then	# the macOS of this computer, unless set
	export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-$(sw_vers -productVersion | cut -d. -f1).0}"
fi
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
	extra="--extra-cflags=-mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET"
	jobs=$(sysctl -n hw.ncpu) ;;
*)
	jobs=$(nproc) ;;
esac

# dav1d needs Meson, which runs straight from its source archive
python=$(command -v python3 || command -v python)
[ "$(uname -o 2>/dev/null)" = Msys ] && python=$(command -v python)	# python3 is a store link there
"$python" -c "import sys; sys.exit(sys.version_info < (3, 10))" || { echo "Python 3.10 or newer is needed, found: $python" >&2; exit 1; }
fetch "https://github.com/mesonbuild/meson/releases/download/$MESON_VERSION/meson-$MESON_VERSION.tar.gz" "$deps/src/meson-$MESON_VERSION.tar.gz" $MESON_SHA256
fetch "https://downloads.videolan.org/pub/videolan/dav1d/$DAV1D_VERSION/dav1d-$DAV1D_VERSION.tar.xz" "$deps/src/dav1d-$DAV1D_VERSION.tar.xz" $DAV1D_SHA256
cd "$deps/build"
unpack "../src/meson-$MESON_VERSION.tar.gz" "meson-$MESON_VERSION"
unpack "../src/dav1d-$DAV1D_VERSION.tar.xz" "dav1d-$DAV1D_VERSION"
rm -rf dav1d-build
"$python" "$deps/build/meson-$MESON_VERSION/meson.py" setup dav1d-build "dav1d-$DAV1D_VERSION" --prefix="$deps/dav1d" --libdir=lib \
	--buildtype=release --default-library=static -Denable_tools=false -Denable_tests=false
ninja -C dav1d-build install
cp "dav1d-$DAV1D_VERSION/COPYING" "$deps/dav1d/"

# FFmpeg asks pkg-config where dav1d is; Windows and macOS have none
cat > "$deps/build/pkg-config" <<EOF
#!/bin/sh
case "\$*" in
*--version*) echo 1 ;;
*dav1d*)
	case "\$*" in
	*--cflags*) echo "-I$deps/dav1d/include" ;;
	*--libs*) echo "-L$deps/dav1d/lib -ldav1d" ;;
	*--modversion*) echo $DAV1D_VERSION ;;
	esac ;;
*) exit 1 ;;
esac
EOF
chmod +x "$deps/build/pkg-config"

cd "$src"
./configure --prefix="$deps/ffmpeg" $extra \
	--enable-static --disable-shared --enable-pic \
	--disable-autodetect --enable-zlib \
	--enable-libdav1d --pkg-config="$deps/build/pkg-config" \
	--disable-programs --disable-doc --disable-network \
	--disable-avdevice --disable-avfilter --disable-swresample \
	--disable-encoders --disable-muxers --disable-protocols \
	--disable-devices --disable-filters --disable-hwaccels \
	--disable-debug
$make -j"$jobs"
$make install
cp COPYING.LGPLv2.1 "$deps/ffmpeg/"
echo "$VERSION" > "$deps/ffmpeg/VERSION"
echo "FFmpeg $VERSION -> $deps/ffmpeg"
