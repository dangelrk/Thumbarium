# Third-party notices

Thumbarium itself is licensed under the GNU General Public License, version 3
or later (see `LICENSE`). This file lists what comes from someone else.

## Included in this repository

| Component | Where | License |
|---|---|---|
| Lucide icons 1.96.0, © Lucide Icons and Contributors, partly derived from Feather, © Cole Bemis | `icons/lucide/` | ISC, Feather parts MIT; see `icons/lucide/LICENSE` |
| Monocypher 4.0.3, © Loup Vaillant, Michael Savage, Fabio Scotoni, unmodified | `thirdparty/monocypher/` | BSD-2-Clause or CC0-1.0; see `thirdparty/monocypher/LICENCE.md` |
| SQLite3 Multiple Ciphers 2.8.0, © Ulrich Telle, with SQLite 3.54.1 (public domain), unmodified | `thirdparty/sqlite3mc/` | MIT; see `thirdparty/sqlite3mc/LICENSE` |
| SQLite driver of Qt 6.12.1, © The Qt Company Ltd., unmodified | `thirdparty/qt/sqlite/` | LGPL-3.0 / GPL, as Qt |

## Libraries

| Component | License |
|---|---|
| Qt 6 | LGPL-3.0 / GPL |
| FFmpeg 9.0.3 (libavformat, libavcodec, libswscale, libavutil), unmodified, built by `scripts/build-ffmpeg.sh` without GPL or nonfree parts | LGPL-2.1-or-later |
| dav1d 1.5.5 (VideoLAN and dav1d authors), unmodified, built by `scripts/build-ffmpeg.sh` | BSD-2-Clause |
| LibRaw 0.22.3 (LibRaw LLC, based on dcraw by Dave Coffin), unmodified, built by `scripts/build-photolibs.sh` | LGPL-2.1 or CDDL-1.0, used here under LGPL-2.1 |
| Exiv2 0.28.9, unmodified, built by `scripts/build-photolibs.sh` | GPL-2.0-or-later |
| MuPDF 1.28.7 (Artifex Software), unmodified, built by `scripts/build-mupdf.sh` for PDF only | AGPL-3.0 |
| libarchive 3.8.12 (Tim Kientzle and others), unmodified, built by `scripts/build-libarchive.sh` | BSD-2-Clause, small parts BSD-3-Clause or public domain, BLAKE2 under CC0-1.0; see its `COPYING` |
| zlib | zlib |

Parts of these libraries come from others:

- FFmpeg: this software is based in part on the work of the Independent JPEG
  Group.
- LibRaw: DCB demosaicing and FBDD noise reduction, © Jacek Gozdz (BSD-3-Clause);
  X3F support, © Roland Karlsson (BSD-3-Clause); parts of the Adobe DNG SDK,
  © Adobe Systems (MIT). See `COPYRIGHT` in its source archive.
- SQLite3 Multiple Ciphers: SHA-2, © Olivier Gay (BSD-3-Clause); AES from BearSSL,
  © Thomas Pornin (MIT); AEGIS, © Frank Denis (MIT); miniz, © RAD Game Tools, Valve
  Software, Rich Geldreich and Tenacious Software (MIT). Their texts are in
  `install/licenses/SQLite3MultipleCiphers-other-notices.txt`.
- MuPDF: FreeType (FreeType License), jbig2dec (AGPL-3.0), Little CMS (MIT),
  libjpeg of the Independent JPEG Group, OpenJPEG (BSD-2-Clause), Brotli (MIT),
  fonts by URW++ (SIL OFL 1.1) and Droid Sans Fallback (Apache-2.0); character
  maps by Adobe (BSD-3-Clause) and smaller parts listed in
  `MuPDF-other-notices.txt`, which `scripts/build-mupdf.sh` collects.

## With ready-made packages

Packages also contain the runtime libraries of the compiler: with MinGW these
are libstdc++ and libgcc (GPL-3.0 with GCC Runtime Library Exception) and
winpthreads (MIT, BSD-3-Clause). On macOS the C++ library and zlib are part of
the system and not in the package. Qt itself includes further components,
see `thirdparty/qt/Qt-third-party-licenses.txt` and
<https://doc.qt.io/qt-6/licenses-used-in-qt.html>.

Every package must come with the license texts of everything named here and
with this file.

## Source code / Quellcode

The complete source of the ready-made Windows and macOS packages can be downloaded free of
charge from the addresses below, all of it unmodified. The packages as a whole
are distributed under the GPL, version 3; the LGPL libraries in them may be used
under it as well. MuPDF in them stays under the AGPL, version 3, which section 13
of the GPL allows to combine.

Der vollständige Quellcode der fertigen Pakete für Windows und macOS ist unter diesen Adressen
kostenlos zu bekommen, alles unverändert:

| Component | Source archive |
|---|---|
| Thumbarium, with all build scripts | <https://github.com/dangelrk/Thumbarium> (the tag of the version) |
| Qt 6.12.1, qtbase | <https://download.qt.io/archive/qt/6.12/6.12.1/submodules/qtbase-everywhere-src-6.12.1.tar.xz> |
| Qt 6.12.1, qtsvg | <https://download.qt.io/archive/qt/6.12/6.12.1/submodules/qtsvg-everywhere-src-6.12.1.tar.xz> |
| Qt 6.12.1, qtimageformats | <https://download.qt.io/archive/qt/6.12/6.12.1/submodules/qtimageformats-everywhere-src-6.12.1.tar.xz> |
| Qt 6.12.1, qttranslations | <https://download.qt.io/archive/qt/6.12/6.12.1/submodules/qttranslations-everywhere-src-6.12.1.tar.xz> |
| FFmpeg 9.0.3 | <https://ffmpeg.org/releases/ffmpeg-9.0.3.tar.xz> |
| dav1d 1.5.5 | <https://downloads.videolan.org/pub/videolan/dav1d/1.5.5/dav1d-1.5.5.tar.xz> |
| LibRaw 0.22.3 | <https://www.libraw.org/data/LibRaw-0.22.3.tar.gz> |
| Exiv2 0.28.9 | <https://github.com/Exiv2/exiv2/archive/refs/tags/v0.28.9.tar.gz> |
| MuPDF 1.28.7 | <https://mupdf.com/downloads/archive/mupdf-1.28.7-source.tar.gz> |
| libarchive 3.8.12 | <https://github.com/libarchive/libarchive/releases/download/v3.8.12/libarchive-3.8.12.tar.xz> |

`docs/BUILD.md` in the Thumbarium source explains how to build everything. The
scripts there download FFmpeg, dav1d, LibRaw, Exiv2, MuPDF and libarchive by themselves and check
their SHA-256; Qt comes from the Qt installer or from the archives above.

So baut man selbst: siehe `docs/BUILD.md`. Die Skripte dort laden FFmpeg, dav1d,
LibRaw, Exiv2, MuPDF und libarchive selbst herunter und prüfen die Prüfsummen; Qt kommt aus dem
Qt-Installer oder aus den Archiven oben.
