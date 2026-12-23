# Third-party notices

Thumbarium itself is licensed under the GNU General Public License, version 3
or later (see `LICENSE`). This file lists what comes from someone else.

## Included in this repository

| Component | Where | License |
|---|---|---|
| Lucide icons 1.96.0, © Lucide Icons and Contributors, partly derived from Feather, © Cole Bemis | `icons/lucide/` | ISC, Feather parts MIT; see `icons/lucide/LICENSE` |

## Libraries

| Component | License |
|---|---|
| Qt 6 | LGPL-3.0 / GPL |
| FFmpeg 9.0.3 (libavformat, libavcodec, libswscale, libavutil), unmodified, built by `scripts/build-ffmpeg.sh` without GPL or nonfree parts | LGPL-2.1-or-later |
| dav1d 1.5.5 (VideoLAN and dav1d authors), unmodified, built by `scripts/build-ffmpeg.sh` | BSD-2-Clause |
| LibRaw 0.22.3 (LibRaw LLC, based on dcraw by Dave Coffin), unmodified, built by `scripts/build-photolibs.sh` | LGPL-2.1 or CDDL-1.0, used here under LGPL-2.1 |
| Exiv2 0.28.9, unmodified, built by `scripts/build-photolibs.sh` | GPL-2.0-or-later |
| zlib | zlib |

Parts of these libraries come from others:

- FFmpeg: this software is based in part on the work of the Independent JPEG
  Group.
- LibRaw: DCB demosaicing and FBDD noise reduction, © Jacek Gozdz (BSD-3-Clause);
  X3F support, © Roland Karlsson (BSD-3-Clause); parts of the Adobe DNG SDK,
  © Adobe Systems (MIT). See `COPYRIGHT` in its source archive.

## With ready-made packages

Packages also contain the runtime libraries of the compiler: with MinGW these
are libstdc++ and libgcc (GPL-3.0 with GCC Runtime Library Exception) and
winpthreads (MIT, BSD-3-Clause). Qt itself includes further components, listed
at <https://doc.qt.io/qt-6/licenses-used-in-qt.html>.

Every package must come with the license texts of everything named here and with
the corresponding source: Thumbarium, the build scripts, the exact archives they
download, and Qt.
