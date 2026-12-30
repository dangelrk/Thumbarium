#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Ronny Krueger
# Baut die Windows-Pakete nach build/release/:
#   Thumbarium-Setup-<version>.exe      Installer
#   Thumbarium-<version>-portable.zip   ohne Installation, für den USB-Stick
# In der Git-Bash, nach dem ersten Bau (docs/BUILD.md), mit Qt, MinGW, CMake
# und Ninja im PATH.
#   ISCC        Inno-Setup-Compiler (Vorgabe: C:\Program Files\Inno Setup)
#   QT_LICENSE  Lizenztexte von Qt (Vorgabe: C:\Qt\Licenses\LICENSE)
set -eu
cd "$(dirname "$0")/../.."
ISCC=${ISCC:-"/c/Program Files/Inno Setup/ISCC.exe"}
QT_LICENSE=${QT_LICENSE:-/c/Qt/Licenses/LICENSE}
VERSION=$(sed -n 's/^project(Thumbarium VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
[ -n "$VERSION" ] || { echo "Version nicht gefunden" >&2; exit 1; }
[ -f "$ISCC" ] || { echo "ISCC nicht gefunden: $ISCC" >&2; exit 1; }
grep -q '^CMAKE_BUILD_TYPE:[A-Z]*=Release$' build/CMakeCache.txt || { echo "build/ ist kein Release-Bau, siehe docs/BUILD.md" >&2; exit 1; }
MINGW=$(dirname "$(dirname "$(command -v g++)")")
QT=$(dirname "$(dirname "$(command -v windeployqt)")")

cmake --build build --target thumbarium

S=build/setup
rm -rf "$S"
mkdir -p "$S/app/translations" "$S/licenses" build/release
strip -o "$S/app/thumbarium.exe" build/thumbarium.exe
# SQLite steckt im Programm, die Datenbanktreiber von Qt braucht es nicht; Widgets zeichnen ohne OpenGL
windeployqt --release --no-translations --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler \
    --skip-plugin-types generic,networkinformation,sqldrivers,tls \
    "$S/app/thumbarium.exe" >/dev/null
# Texte der Standardknöpfe und Dateidialoge
cp "$QT/translations/qtbase_de.qm" "$S/app/translations/"

# Nichts vergessen, und nichts darf ins Netz können
for f in Qt6Core.dll Qt6Sql.dll Qt6Svg.dll libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll \
         platforms/qwindows.dll \
         imageformats/qjpeg.dll imageformats/qgif.dll imageformats/qtiff.dll imageformats/qwebp.dll; do
    [ -f "$S/app/$f" ] || { echo "$f fehlt im Paket" >&2; exit 1; }
done
[ ! -f "$S/app/Qt6Network.dll" ] || { echo "Qt6Network gehört nicht ins Paket" >&2; exit 1; }

L=$S/licenses
cp LICENSE "$L/LICENSE.txt"
cp THIRD-PARTY-NOTICES.md "$L/THIRD-PARTY-NOTICES.txt"
cp icons/lucide/LICENSE "$L/Lucide-LICENSE.txt"
cp "$QT_LICENSE" "$L/Qt-LICENSE.txt"
cp thirdparty/qt/Qt-third-party-licenses.txt "$L/"
cp deps/ffmpeg/COPYING.LGPLv2.1 "$L/FFmpeg-COPYING.LGPLv2.1.txt"
cp deps/dav1d/COPYING "$L/dav1d-COPYING.txt"
cp deps/libraw/COPYRIGHT "$L/LibRaw-COPYRIGHT.txt"
cp deps/libraw/LICENSE.LGPL "$L/LibRaw-LICENSE.LGPL.txt"
cp deps/exiv2/COPYING "$L/Exiv2-COPYING.txt"
cp deps/mupdf/licenses/*.txt "$L/"
[ -f "$L/MuPDF-other-notices.txt" ] || { echo "Lizenztexte von MuPDF fehlen, bitte scripts/build-mupdf.sh noch einmal ausführen" >&2; exit 1; }
cp deps/libarchive/COPYING "$L/libarchive-COPYING.txt"
cp thirdparty/monocypher/LICENCE.md "$L/Monocypher-LICENCE.txt"
cp thirdparty/sqlite3mc/LICENSE "$L/SQLite3MultipleCiphers-LICENSE.txt"
cp install/licenses/SQLite3MultipleCiphers-other-notices.txt "$L/"
cp "$MINGW/licenses/zlib/copying.txt" "$L/zlib-copying.txt"
cp "$MINGW/licenses/gcc/COPYING3" "$L/GCC-COPYING3.txt"
cp "$MINGW/licenses/gcc/COPYING.RUNTIME" "$L/GCC-COPYING.RUNTIME.txt"
cp "$MINGW/licenses/winpthreads/COPYING" "$L/winpthreads-COPYING.txt"
cp "$MINGW/licenses/mingw-w64/COPYING.MinGW-w64-runtime.txt" "$L/MinGW-w64-runtime.txt"

"$ISCC" -q "-dAppVer=$VERSION" "-dStage=$(cygpath -w "$PWD/$S")" \
    "-o$(cygpath -w "$PWD/build/release")" "$(cygpath -w "$PWD/install/windows/Thumbarium.iss")"

# Mit portable.txt daneben liegen auch die Einstellungen im Programmordner, in portable.ini.
# Die darf nicht im Paket sein: Beim Entpacken über eine ältere Version wären sie sonst weg.
P=$S/zip/Thumbarium
mkdir -p "$P"
cp -r "$S/app/." "$P/"
cp -r "$L" "$P/licenses"
echo "Thumbarium: Einstellungen in diesem Ordner / settings in this folder (portable.ini)" > "$P/portable.txt"
ZIP=$PWD/build/release/Thumbarium-$VERSION-portable.zip
rm -f "$ZIP"
(cd "$S/zip" && cmake -E tar cf "$(cygpath -m "$ZIP")" --format=zip Thumbarium)

ls -l "build/release/Thumbarium-Setup-$VERSION.exe" "$ZIP"
