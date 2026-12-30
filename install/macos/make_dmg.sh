#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Ronny Krueger
# Baut das macOS-Paket (Apple Silicon) nach build/release/:
#   Thumbarium-<version>-macOS.dmg
# Aufbau wie die Mac-Pakete von AmiCloud (AmiCloudCore/tools/make_mac_package.sh).
# Nach dem ersten Bau (docs/BUILD.md), mit Qt aus dem Qt-Installer, CMake und
# Ninja im PATH.
#   QT_LICENSE     Lizenztexte von Qt (Vorgabe: ~/Qt/Licenses/LICENSE)
#   SIGN_IDENTITY  Zertifikat zum Signieren (Vorgabe: -, nur ad hoc)
set -eu
cd "$(dirname "$0")/../.."
QT_LICENSE=${QT_LICENSE:-$HOME/Qt/Licenses/LICENSE}
SIGN_IDENTITY=${SIGN_IDENTITY:--}
fail() { echo "$*" >&2; exit 1; }
VERSION=$(sed -n 's/^project(Thumbarium VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
[ -n "$VERSION" ] || fail "Version nicht gefunden"
[ -f "$QT_LICENSE" ] || fail "Lizenztexte von Qt nicht gefunden: $QT_LICENSE"
grep -q '^CMAKE_BUILD_TYPE:[A-Z]*=Release$' build/CMakeCache.txt || fail "build/ ist kein Release-Bau, siehe docs/BUILD.md"
command -v macdeployqt >/dev/null || fail "macdeployqt nicht im PATH"
QT=$(dirname "$(dirname "$(command -v macdeployqt)")")

cmake --build build --target thumbarium

S=build/dmg
APP=$S/image/Thumbarium.app
C=$APP/Contents
rm -rf "$S"
mkdir -p "$S/image" build/release
ditto build/thumbarium.app "$APP"
strip -x "$C/MacOS/thumbarium"
# Meldet Fehler zu Datenbanktreibern, die gleich wieder wegfallen, deshalb nur
# ins Protokoll; ob alles da ist, wird unten geprüft
macdeployqt "$APP" -no-codesign > "$S/macdeployqt.log" 2>&1 || fail "macdeployqt: siehe $S/macdeployqt.log"

# SQLite steckt im Programm, die Datenbanktreiber von Qt braucht es nicht. Die Bildschirmtastatur brächte QtQuick
# und QtNetwork mit.
rm -rf "$C/PlugIns/sqldrivers"
rm -rf "$C/PlugIns/platforminputcontexts"
for f in "$C"/Frameworks/*; do
    case ${f##*/} in
    QtCore.framework|QtGui.framework|QtWidgets.framework|QtSql.framework|QtSvg.framework|QtDBus.framework) ;;
    *) rm -rf "$f" ;;
    esac
done

# Texte der Standardknöpfe und Dateidialoge
mkdir -p "$C/Resources/translations"
cp "$QT/translations/qtbase_de.qm" "$C/Resources/translations/"
printf '[Paths]\nPlugins = PlugIns\nTranslations = Resources/translations\n' > "$C/Resources/qt.conf"

# Qt kommt für Intel und Apple Silicon, gebraucht wird nur eines
find "$C/Frameworks" "$C/PlugIns" -type f | while read -r f; do
    if lipo -archs "$f" 2>/dev/null | grep -q ' '; then lipo -thin arm64 "$f" -output "$f"; fi
done

# Nichts vergessen, und nichts darf ins Netz können
for f in platforms/libqcocoa.dylib styles/libqmacstyle.dylib iconengines/libqsvgicon.dylib \
         imageformats/libqjpeg.dylib imageformats/libqgif.dylib imageformats/libqtiff.dylib imageformats/libqwebp.dylib; do
    [ -f "$C/PlugIns/$f" ] || fail "$f fehlt im Paket"
done
find "$C/MacOS" "$C/Frameworks" "$C/PlugIns" -type f | while read -r f; do
    lipo -archs "$f" >/dev/null 2>&1 || continue
    otool -L "$f" | sed -n 's/^	\(.*\) (compatibility.*/\1/p'
done | sort -u > "$S/needed.txt"
[ -s "$S/needed.txt" ] || fail "Abhängigkeiten nicht lesbar"
while read -r lib; do
    case $lib in
    *QtNetwork*) fail "QtNetwork gehört nicht ins Paket" ;;
    /System/*|/usr/lib/*) ;;
    @rpath/*.framework/*|@executable_path/../Frameworks/*)
        name=${lib#@rpath/}
        name=${name#@executable_path/../Frameworks/}
        [ -f "$C/Frameworks/$name" ] || fail "$lib fehlt im Paket" ;;
    @rpath/*|@executable_path/*|@loader_path/*)
        [ -n "$(find "$C/PlugIns" "$C/Frameworks" -name "${lib##*/}")" ] || fail "$lib fehlt im Paket" ;;
    *.dylib|*.framework/*)
        # Plugins nennen als Erstes sich selbst
        [ -n "$(find "$C/PlugIns" -name "${lib##*/}")" ] || fail "$lib liegt außerhalb des Pakets" ;;
    esac
done < "$S/needed.txt"

L=$C/Resources/licenses
mkdir -p "$L"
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
cp -R "$L" "$S/image/Lizenzen"

# Für die Beglaubigung durch Apple braucht ein echtes Zertifikat beides
sign() {
    if [ "$SIGN_IDENTITY" = - ]; then codesign --force --sign - "$@"
    else codesign --force --options runtime --timestamp --sign "$SIGN_IDENTITY" "$@"; fi
}
# Ohne Signatur startet auf Apple Silicon nichts; von innen nach außen
xattr -cr "$APP"
find "$C/PlugIns" -name '*.dylib' | while read -r f; do sign "$f"; done
for f in "$C"/Frameworks/*.framework; do sign "$f"; done
sign "$APP"
codesign --verify --deep --strict "$APP"

MINOS=$(plutil -extract LSMinimumSystemVersion raw "$C/Info.plist")
M=$(otool -l "$C/MacOS/thumbarium" | awk '/minos/{print $2; exit}')
[ "$M" = "$MINOS" ] || fail "Programm verlangt macOS $M, Info.plist nennt $MINOS"
# Bibliotheken für ein neueres macOS meldet der Linker nur als Warnung
for f in deps/*/lib/*.a; do
    M=$(otool -l "$f" 2>/dev/null | awk '/minos/{print $2}' | sort -t. -k1,1n -k2,2n | tail -1)
    [ -z "$M" ] || [ "$(printf '%s\n%s\n' "$M" "$MINOS" | sort -t. -k1,1n -k2,2n | tail -1)" = "$MINOS" ] || fail "$f verlangt macOS $M, das Programm $MINOS: deps/ neu bauen"
done
{
    echo "Thumbarium $VERSION fuer macOS (Apple Silicon, ab macOS ${MINOS%.0})"
    echo
    echo "Thumbarium: nach Programme ziehen."
    echo
    if [ "$SIGN_IDENTITY" = - ]; then
        echo "Das Programm ist nicht bei Apple signiert. Beim ersten Start unter"
        echo "Systemeinstellungen > Datenschutz & Sicherheit freigeben."
        echo
    fi
    echo "Benutzung auf eigene Gefahr. Lizenz: GPL-3.0-or-later,"
    echo "alle Lizenztexte liegen im Ordner Lizenzen."
    echo "Quellen: https://github.com/dangelrk/Thumbarium"
} > "$S/image/LIESMICH.txt"

ln -s /Applications "$S/image/Programme"
DMG=build/release/Thumbarium-$VERSION-macOS.dmg
rm -f "$DMG"
hdiutil create -quiet -volname "Thumbarium $VERSION" -srcfolder "$S/image" -fs HFS+ -format UDZO "$DMG"
hdiutil verify -quiet "$DMG"
ls -l "$DMG"
