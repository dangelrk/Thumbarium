// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "filetype.h"

#include <QHash>

static const QHash<QString, FileType::Generic> &extensions()
{
	static const QHash<QString, FileType::Generic> map = [] {
		QHash<QString, FileType::Generic> res;
		const auto add = [&res](FileType::Generic type, const char *list) {
			const QStringList names = QString::fromLatin1(list).split(' ');
			for(const QString &name : names) res.insert(name, type);
		};

		add(FileType::GT_IMAGE, "jpg jpeg jpe jfif png gif bmp pbm pgm ppm xbm xpm tif tiff tga webp heic heif hif avif");
		add(FileType::GT_RAWIMAGE, "raw rw2 crw cr2 cr3 dng nef nrw arw sr2 srf orf raf pef rwl srw 3fr iiq erf mrw x3f");
		add(FileType::GT_VIDEO, "mkv avi mp4 m4v mov wmv asf mpg mpeg m2v vob ts m2ts mts webm flv f4v 3gp 3g2 ogv ogm divx rm rmvb dv mxf");
		add(FileType::GT_AUDIO, "mp3 flac wav ogg oga opus m4a aac wma aif aiff ape wv mka");
		add(FileType::GT_DOCUMENT, "pdf");
		// no source code and the like: there are too many of them, and nothing to see
		add(FileType::GT_TEXT, "txt md nfo log srt cue m3u m3u8 pls");
		add(FileType::GT_OFFICE, "docx xlsx pptx odt ods odp epub");
		add(FileType::GT_ARCHIVE, "zip cbz tar");

		return res;
	}();

	return map;
}

FileType::Generic FileType::fromFileName(const QString &filename)
{
	const qsizetype p = filename.lastIndexOf('.');

	if(p == -1) return GT_UNKNOWN;

	return extensions().value(filename.mid(p + 1).toLower(), GT_UNKNOWN);
}
