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

# Qt has a FreeType as well and may export it. Mixing both crashes, so the one in
# here gets names of its own. FT_MulFix is a macro at times and cannot have one, but
# it only multiplies two numbers.
cat thirdparty/freetype/include/freetype/*.h thirdparty/freetype/include/freetype/internal/*.h | tr '\r\n' '  ' |
	grep -oE 'FT_(EXPORT|BASE)\([^)]*\) *[A-Za-z_0-9]+' | sed 's/.*[ )]//' | sort -u | grep -vx FT_MulFix |
	sed 's/.*/#define & thumbarium_&/' > ft-names.h
[ "$(wc -l < ft-names.h)" -gt 200 ] || { echo "names of FreeType not found" >&2; exit 1; }

# Fonts: the 14 every PDF may expect and one for Chinese, Japanese and Korean;
# without "tofu" fonts for all scripts of the world would come along.
# SSE is only for straightening scans, and GCC does not compile it without -msse4.1
$make -j"$jobs" libs build=release OUT=build/thumbarium \
	html=no xps=no svg=no extract=no mujs=no tofu=yes tofu_cjk_ext=yes \
	HAVE_X11=no HAVE_GLUT=no HAVE_CURL=no HAVE_LIBCRYPTO=no USE_SYSTEM_ZLIB=yes \
	XCFLAGS="-include ft-names.h -fPIC -w -DARCH_HAS_SSE=0 -DFZ_ENABLE_CBZ=0 -DFZ_ENABLE_IMG=0 -DFZ_ENABLE_OCR_OUTPUT=0 -DFZ_ENABLE_ODT_OUTPUT=0 -DFZ_ENABLE_HYPHEN=0"

if nm build/thumbarium/libmupdf.a build/thumbarium/libmupdf-third.a 2>/dev/null | grep -E ' [TDSBRU] _?FT_' | grep -v 'FT_MulFix$'; then
	echo "these names of FreeType are still the ones Qt uses" >&2
	exit 1
fi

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
# parts that only say it at the top of their source
notice() {	# title file from to: the lines between the two patterns
	printf '\n==== %s\n\n' "$1"
	text=$(sed -n "/$3/,/$4/p" "$2")
	[ -n "$text" ] || { echo "no license text in $2" >&2; exit 1; }
	printf '%s\n' "$text"
}
{
	echo "Parts of MuPDF by others, with their notices"
	notice "Character maps (Adobe)" resources/cmaps/H '^%%Copyright: Copyright' 'POSSIBILITY OF SUCH DAMAGE' | sed 's/^%%Copyright: *//'
	notice "Unicode database (ucdn)" source/fitz/ucdn.c 'Copyright (C)' 'PERFORMANCE OF THIS SOFTWARE'
	notice "Number formatting (ftoa)" source/fitz/ftoa.c 'Copyright (c)' 'OTHER DEALINGS IN THE SOFTWARE'
	notice "AES" source/fitz/crypt-aes.c 'Copyright (C)' 'POSSIBILITY OF SUCH DAMAGE'
	notice "Arcfour" source/fitz/crypt-arc4.c 'Copyright (c)' 'POSSIBILITY OF SUCH DAMAGE'
	notice "MD5" source/fitz/crypt-md5.c 'Author:' 'cut-down "BSD license"'
	notice "ICC header" source/fitz/icc34.h 'Copyright (c)' 'authorization from SunSoft'
	notice "Bidirectional text" source/fitz/bidi.c 'Copyright (C) Picsel' 'Copyright (C) 1999, ASMUS'
	cat <<'EOF'

==== String functions from musl

Copyright © 2005-2020 Rich Felker, et al.

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
EOF
} > "$l/MuPDF-other-notices.txt"
echo "$VERSION" > "$deps/mupdf/VERSION"
echo "MuPDF $VERSION -> $deps/mupdf"
