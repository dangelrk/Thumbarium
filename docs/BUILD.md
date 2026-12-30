# Thumbarium selbst bauen

*How to build Thumbarium yourself: install the tools listed below, get the
source, run four scripts that download and build the libraries, then CMake. The
guide covers Windows and macOS; Linux will follow. The text is in German.*

Wer Thumbarium nur benutzen möchte, braucht das alles nicht, dafür gibt es
fertige Pakete für Windows und macOS. Diese Anleitung ist für alle, die selbst bauen oder
etwas ändern wollen. Sie beschreibt Windows und macOS; Linux wird ergänzt,
sobald dort getestet ist. Hier liegt nur der Quelltext von Thumbarium; Werkzeuge und
Bibliotheken kommen von ihren eigenen Seiten.

## Was man unter Windows braucht

Die Versionen sind die, mit denen entwickelt wird (Stand Dezember 2026). Neuere
Werkzeuge sollten auch gehen.

| Werkzeug | Version | Woher |
|---|---|---|
| Qt mit MinGW | genau 6.12.1, MinGW 15.1.0 | [Qt Online Installer](https://www.qt.io/download-qt-installer-oss), ein kostenloses Qt-Konto ist nötig |
| CMake und Ninja | 3.30.5 und 1.12.1 (mindestens CMake 3.21) | im Qt-Installer unter „Build Tools“ |
| Python | 3.13 (mindestens 3.10) | [python.org](https://www.python.org/downloads/) |
| Git mit Git-Bash | 2.54 | [git-scm.com](https://git-scm.com/downloads/win) |
| Inno Setup, nur für den Installer | 7.1.1 | [jrsoftware.org](https://jrsoftware.org/isdl.php) |

Im Qt-Installer auswählen: unter Qt 6.12.1 „MinGW 15.1.0 64-bit“ und das
Zusatzmodul „Qt Image Formats“, unter „Build Tools“ „MinGW 15.1.0 64-bit“, CMake
und Ninja.

Diese Bibliotheken muss niemand von Hand holen. Vier Skripte laden sie einmalig
herunter, prüfen die Prüfsumme und bauen sie nach `deps/`. Danach braucht der
Bau kein Internet mehr.

| Bibliothek | Version | Wofür | Projektseite | Skript |
|---|---|---|---|---|
| FFmpeg | 9.0.3 | Filme, HEIC | [ffmpeg.org](https://ffmpeg.org/download.html) | `build-ffmpeg.sh` |
| dav1d | 1.5.5 | AV1, AVIF | [videolan.org](https://www.videolan.org/projects/dav1d.html) | `build-ffmpeg.sh` |
| LibRaw | 0.22.3 | RAW-Fotos | [libraw.org](https://www.libraw.org/download) | `build-photolibs.sh` |
| Exiv2 | 0.28.9 | Aufnahmedaten (EXIF) | [exiv2.org](https://exiv2.org/download.html) | `build-photolibs.sh` |
| MuPDF | 1.28.7 | erste Seite von PDFs, Muster von Schriften | [mupdf.com](https://mupdf.com/releases) | `build-mupdf.sh` |
| libarchive | 3.8.12 | Comics in RAR-Dateien (CBR) | [libarchive.org](https://libarchive.org) | `build-libarchive.sh` |

Zum Bauen holt `build-ffmpeg.sh` außerdem [Meson](https://mesonbuild.com) 1.13.1
und unter Windows [NASM](https://www.nasm.us) 2.16.03. Die direkten Adressen der
Quellarchive, auch für Qt, stehen in
[THIRD-PARTY-NOTICES.md](../THIRD-PARTY-NOTICES.md).

SQLite und der dazugehörige Treiber von Qt liegen im Quelltext (`thirdparty/sqlite3mc`,
`thirdparty/qt/sqlite`) und werden mitgebaut. So liest und schreibt jedes System dieselben
Kataloge. Der Treiber gehört zu genau einer Version von Qt, bei einer anderen bricht CMake
mit einem Hinweis ab.

## Kataloge zwischen den Systemen prüfen

`tst_exchange` läuft mit allen anderen Tests und öffnet jeden Katalog in
`tests/data/exchange`. Die Namen sagen, welche Systeme ihn der Reihe nach beschrieben haben.
Auf einem System, von dem dort noch keine sind, legt dieser Aufruf sie an, und schreibt auch
in Kopien der fremden:

```sh
THUMBARIUM_SAMPLES=make build/tests/tst_exchange
```

Was auf dem Mac gerade zu prüfen ist, steht in [MAC-PRUEFUNG.md](MAC-PRUEFUNG.md). Danach die neuen Dateien committen und auf dem anderen System die Tests laufen lassen.
Vorhandene Musterkataloge werden nie ersetzt: Auch spätere Versionen müssen sie lesen können.

## Quelltext holen

```sh
git clone https://github.com/dangelrk/Thumbarium.git
cd Thumbarium
```

Der Ordner darf keine Leerzeichen im Pfad haben, daran scheitern FFmpeg und Qt.

## Unter Windows bauen

In der Git-Bash. Die erste Zeile gilt für Qt in `C:\Qt`, sonst anpassen:

```sh
export PATH=/c/Qt/Tools/mingw1510_64/bin:/c/Qt/6.12.1/mingw_64/bin:/c/Qt/Tools/CMake_64/bin:/c/Qt/Tools/Ninja:$PATH
sh scripts/build-ffmpeg.sh
sh scripts/build-photolibs.sh
sh scripts/build-mupdf.sh
sh scripts/build-libarchive.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.12.1/mingw_64
cmake --build build
ctest --test-dir build -j8 --output-on-failure
```

## Unter Windows starten und weitergeben

Unter Windows findet `build/thumbarium.exe` die Qt-Dateien nur mit dem `PATH`
von oben. Die fertigen Pakete baut, mit [Inno Setup 7](https://jrsoftware.org/isinfo.php):

```sh
sh install/windows/make_setup.sh
```

Danach liegen in `build/release/` der Installer `Thumbarium-Setup-<version>.exe`
und `Thumbarium-<version>-portable.zip`. Das ZIP braucht keine Installation und
behält auch die Einstellungen im eigenen Ordner (`portable.ini`, dafür sorgt `portable.txt`). Zum Aktualisieren reicht es, die neue
Version darüber zu entpacken. Die Version
steht in `CMakeLists.txt`, den Zeitpunkt des Kompilierens zeigt der Über-Dialog.
Beide Pakete sind nicht signiert, Windows warnt deshalb beim ersten Start.

Für Linux gibt es noch keine Pakete.

Nicht enthalten ist die Entwicklung verlustbehaftet komprimierter DNG-Dateien;
von ihnen wird die eingebettete Vorschau gezeigt.

## Unter macOS bauen (Apple Silicon)

Getestet mit macOS 26, Xcode Command Line Tools 26 und Python 3.15. Das fertige
Programm braucht mindestens das macOS, auf dem es gebaut wurde, hier also 26. Für
ein älteres vor allen Schritten `export MACOSX_DEPLOYMENT_TARGET=14.4` setzen; weiter
zurück geht es mit Qt 6.12 nicht.

Gebraucht werden die Command Line Tools (`xcode-select --install`), Python ab
3.10 und aus dem [Qt Online Installer](https://www.qt.io/download-qt-installer-oss)
unter Qt 6.12.1 „macOS“ und das Zusatzmodul „Qt Image Formats“, unter „Build
Tools“ CMake und Ninja. Die Zeilen gelten für Qt in `~/Qt`:

```sh
export PATH=~/Qt/6.12.1/macos/bin:~/Qt/Tools/CMake/CMake.app/Contents/bin:~/Qt/Tools/Ninja:$PATH
sh scripts/build-ffmpeg.sh
sh scripts/build-photolibs.sh
sh scripts/build-mupdf.sh
sh scripts/build-libarchive.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=$HOME/Qt/6.12.1/macos
cmake --build build
ctest --test-dir build -j8 --output-on-failure
open build/thumbarium.app
```

Das Paket zum Weitergeben, `build/release/Thumbarium-<version>-macOS.dmg`,
baut:

```sh
sh install/macos/make_dmg.sh
```

Es ist nur ad hoc signiert und nicht von Apple beglaubigt. Nach dem Herunterladen
sperrt macOS es deshalb beim ersten Start; freigeben lässt es sich unter
Systemeinstellungen → Datenschutz & Sicherheit → „Dennoch öffnen“.

## Linux (vorläufig)

Noch keine fertige Anleitung, nur der bisherige Stand. Die Skripte für die
Bibliotheken sind dieselben.

### Linux (Debian/Ubuntu)

```sh
sudo apt install build-essential python3 cmake ninja-build nasm curl xz-utils zlib1g-dev \
  qt6-base-dev libqt6svg6-dev libqt6sql6-sqlite qt6-image-formats-plugins qt6-tools-dev qt6-l10n-tools
sh scripts/build-ffmpeg.sh
sh scripts/build-photolibs.sh
sh scripts/build-mupdf.sh
sh scripts/build-libarchive.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build -j8 --output-on-failure
```
