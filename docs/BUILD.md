# Thumbarium bauen

Gebraucht werden CMake ab 3.21, Ninja, ein C++17-Compiler und Qt ab 6.4
(Module Widgets, Sql, Svg, Test, LinguistTools). Entwickelt wird mit Qt 6.12.

Zwei Skripte laden einmalig Quellen in fester Version mit geprüfter Prüfsumme
und bauen daraus statische Bibliotheken nach `deps/`: `scripts/build-ffmpeg.sh`
(FFmpeg und dav1d, für Filme, HEIC und AVIF; braucht Python 3) und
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
brew install cmake ninja qt python3
sh scripts/build-ffmpeg.sh
sh scripts/build-photolibs.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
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
