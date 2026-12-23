# Thumbarium bauen

Gebraucht werden CMake ab 3.21, Ninja, ein C++17-Compiler und Qt ab 6.4
(Module Widgets, Sql, Svg, Test). Entwickelt wird mit Qt 6.12.

## Windows (Qt-Installer, MinGW)

In der Git-Bash:

```sh
export PATH=/c/Qt/Tools/mingw1510_64/bin:/c/Qt/6.12.0/mingw_64/bin:/c/Qt/Tools/CMake_64/bin:/c/Qt/Tools/Ninja:$PATH
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build build
ctest --test-dir build -j8 --output-on-failure
```

## macOS (Apple Silicon)

Noch nicht getestet.

```sh
brew install cmake ninja qt
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build
ctest --test-dir build -j8 --output-on-failure
open build/thumbarium.app
```

## Linux (Debian/Ubuntu)

```sh
sudo apt install build-essential cmake ninja-build qt6-base-dev libqt6svg6-dev libqt6sql6-sqlite
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build -j8 --output-on-failure
```
