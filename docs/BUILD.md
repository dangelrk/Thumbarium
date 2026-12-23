# Thumbarium selbst bauen

*How to build Thumbarium yourself: install the tools listed below, get the
source, run two scripts that download and build the libraries, then CMake. The
guide covers Windows; macOS and Linux will follow. The text is in German.*

Wer Thumbarium nur benutzen möchte, braucht das alles nicht, dafür gibt es
fertige Pakete für Windows. Diese Anleitung ist für alle, die selbst bauen oder
etwas ändern wollen. Sie beschreibt Windows; macOS und Linux werden ergänzt,
sobald dort getestet ist. Hier liegt nur der Quelltext von Thumbarium; Werkzeuge und
Bibliotheken kommen von ihren eigenen Seiten.

## Was man unter Windows braucht

Die Versionen sind die, mit denen entwickelt wird (Stand Dezember 2026). Neuere
Werkzeuge sollten auch gehen.

| Werkzeug | Version | Woher |
|---|---|---|
| Qt mit MinGW | 6.12.0, MinGW 15.1.0 (mindestens Qt 6.4) | [Qt Online Installer](https://www.qt.io/download-qt-installer-oss), ein kostenloses Qt-Konto ist nötig |
| CMake und Ninja | 3.30.5 und 1.12.1 (mindestens CMake 3.21) | im Qt-Installer unter „Build Tools“ |
| Python | 3.13 (mindestens 3.10) | [python.org](https://www.python.org/downloads/) |
| Git mit Git-Bash | 2.54 | [git-scm.com](https://git-scm.com/downloads/win) |
| Inno Setup, nur für den Installer | 7.1.1 | [jrsoftware.org](https://jrsoftware.org/isdl.php) |

Im Qt-Installer auswählen: unter Qt 6.12.0 „MinGW 15.1.0 64-bit“ und das
Zusatzmodul „Qt Image Formats“, unter „Build Tools“ „MinGW 15.1.0 64-bit“, CMake
und Ninja.

Diese Bibliotheken muss niemand von Hand holen. Zwei Skripte laden sie einmalig
herunter, prüfen die Prüfsumme und bauen sie nach `deps/`. Danach braucht der
Bau kein Internet mehr.

| Bibliothek | Version | Wofür | Projektseite | Skript |
|---|---|---|---|---|
| FFmpeg | 9.0.3 | Filme, HEIC | [ffmpeg.org](https://ffmpeg.org/download.html) | `build-ffmpeg.sh` |
| dav1d | 1.5.5 | AV1, AVIF | [videolan.org](https://www.videolan.org/projects/dav1d.html) | `build-ffmpeg.sh` |
| LibRaw | 0.22.3 | RAW-Fotos | [libraw.org](https://www.libraw.org/download) | `build-photolibs.sh` |
| Exiv2 | 0.28.9 | Aufnahmedaten (EXIF) | [exiv2.org](https://exiv2.org/download.html) | `build-photolibs.sh` |

Zum Bauen holt `build-ffmpeg.sh` außerdem [Meson](https://mesonbuild.com) 1.13.1
und unter Windows [NASM](https://www.nasm.us) 2.16.03. Die direkten Adressen der
Quellarchive, auch für Qt, stehen in
[THIRD-PARTY-NOTICES.md](../THIRD-PARTY-NOTICES.md).

## Quelltext holen

```sh
git clone https://github.com/dangelrk/Thumbarium.git
cd Thumbarium
```

Der Ordner darf keine Leerzeichen im Pfad haben, daran scheitern FFmpeg und Qt.

## Unter Windows bauen

In der Git-Bash. Die erste Zeile gilt für Qt in `C:\Qt`, sonst anpassen:

```sh
export PATH=/c/Qt/Tools/mingw1510_64/bin:/c/Qt/6.12.0/mingw_64/bin:/c/Qt/Tools/CMake_64/bin:/c/Qt/Tools/Ninja:$PATH
sh scripts/build-ffmpeg.sh
sh scripts/build-photolibs.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build build
ctest --test-dir build -j8 --output-on-failure
```

## Starten und weitergeben

Unter Windows findet `build/thumbarium.exe` die Qt-Dateien nur mit dem `PATH`
von oben. Die fertigen Pakete baut, mit [Inno Setup 7](https://jrsoftware.org/isinfo.php):

```sh
sh install/windows/make_setup.sh
```

Danach liegen in `build/release/` der Installer `Thumbarium-Setup-<version>.exe`
und `Thumbarium-<version>-portable.zip`. Das ZIP braucht keine Installation und
behält auch die Einstellungen im eigenen Ordner (`portable.ini`). Die Version
steht in `CMakeLists.txt`, den Zeitpunkt des Kompilierens zeigt der Über-Dialog.
Beide Pakete sind nicht signiert, Windows warnt deshalb beim ersten Start.

Für macOS und Linux gibt es noch keine Pakete.

Nicht enthalten ist die Entwicklung verlustbehaftet komprimierter DNG-Dateien;
von ihnen wird die eingebettete Vorschau gezeigt.

## macOS und Linux (vorläufig)

Noch keine fertige Anleitung, nur der bisherige Stand. Die Skripte für die
Bibliotheken sind dieselben.

### macOS (Apple Silicon), noch nicht getestet

```sh
xcode-select --install   # falls noch nicht vorhanden
brew install cmake ninja python3 qtbase qtsvg qtimageformats qttools qttranslations
sh scripts/build-ffmpeg.sh
sh scripts/build-photolibs.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix)"
cmake --build build
ctest --test-dir build -j8 --output-on-failure
open build/thumbarium.app
```

### Linux (Debian/Ubuntu)

```sh
sudo apt install build-essential python3 cmake ninja-build nasm curl xz-utils zlib1g-dev \
  qt6-base-dev libqt6svg6-dev libqt6sql6-sqlite qt6-image-formats-plugins qt6-tools-dev qt6-l10n-tools
sh scripts/build-ffmpeg.sh
sh scripts/build-photolibs.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build -j8 --output-on-failure
```
