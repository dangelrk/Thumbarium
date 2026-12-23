# Thumbarium bauen

Der Ordner darf keine Leerzeichen im Pfad haben, daran scheitern FFmpeg und Qt.

Gebraucht werden CMake ab 3.21, Ninja, ein C++17-Compiler und Qt ab 6.4
(Module Widgets, Sql, Svg, Test, LinguistTools). Entwickelt wird mit Qt 6.12.

Zwei Skripte laden einmalig Quellen in fester Version mit geprüfter Prüfsumme
und bauen daraus statische Bibliotheken nach `deps/`: `scripts/build-ffmpeg.sh`
(FFmpeg und dav1d, für Filme, HEIC und AVIF; braucht Python ab 3.10 im `PATH`) und
`scripts/build-photolibs.sh` (LibRaw und Exiv2, für RAW und EXIF). Danach
braucht der Bau kein Internet mehr.

## Windows (Qt-Installer, MinGW)

In der Git-Bash:

```sh
export PATH=/c/Qt/Tools/mingw1510_64/bin:/c/Qt/6.12.0/mingw_64/bin:/c/Qt/Tools/CMake_64/bin:/c/Qt/Tools/Ninja:$PATH
sh scripts/build-ffmpeg.sh
sh scripts/build-photolibs.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build build
ctest --test-dir build -j8 --output-on-failure
```

## macOS (Apple Silicon)

Noch nicht getestet.

```sh
xcode-select --install   # falls noch nicht vorhanden
brew install cmake ninja python3 qtbase qtsvg qttools qttranslations
sh scripts/build-ffmpeg.sh
sh scripts/build-photolibs.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix)"
cmake --build build
ctest --test-dir build -j8 --output-on-failure
open build/thumbarium.app
```

## Linux (Debian/Ubuntu)

```sh
sudo apt install build-essential python3 cmake ninja-build nasm curl xz-utils zlib1g-dev \
  qt6-base-dev libqt6svg6-dev libqt6sql6-sqlite qt6-tools-dev qt6-l10n-tools
sh scripts/build-ffmpeg.sh
sh scripts/build-photolibs.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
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
steht in `CMakeLists.txt`. Beide Pakete sind nicht signiert, Windows warnt
deshalb beim ersten Start.

Für macOS und Linux gibt es noch keine Pakete.

Nicht enthalten ist die Entwicklung verlustbehaftet komprimierter DNG-Dateien;
von ihnen wird die eingebettete Vorschau gezeigt.
