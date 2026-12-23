// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QString>

class FileType
{
	public:
		enum Generic {
			GT_UNKNOWN		= 0,
			GT_IMAGE		= 1,
			GT_RAWIMAGE		= 2,
			GT_VIDEO		= 3,
			GT_AUDIO		= 4
		};

		enum Specific {
			ST_UNKNOWN		= 0,

			// IMAGE
			ST_IMAGEMIN		= 10000,
			ST_JPEG,
			ST_PNG,
			ST_BMP,
			ST_GIF,
			ST_PBM,
			ST_PGM,
			ST_PPM,
			ST_XBM,
			ST_XPM,
			ST_TIF,
			ST_TGA,

			ST_IMAGEMAX,

			// RAWIMAGE
			ST_RAWIMAGEMIN	= 20000,
			ST_RAW,
			ST_RW2,
			ST_CRW,
			ST_DNG,

			ST_RAWIMAGEMAX,

			// VIDEO
			ST_VIDEOMIN		= 30000,
			ST_MKV,
			ST_AVI,
			ST_MP4,
			ST_MOV,

			ST_VIDEOMAX,

			// AUDIO
			ST_AUDIOMIN		= 40000,
			ST_MP3,
			ST_FLAC,
			ST_WAV,

			ST_AUDIOMAX
		};

		static bool analyzeExtension(const QString &filename, Generic &generic, Specific &specific);
};
