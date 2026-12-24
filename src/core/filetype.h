// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QString>

class FileType
{
	public:
		// stored in the catalog, never renumber
		enum Generic {
			GT_UNKNOWN	= 0,
			GT_IMAGE	= 1,
			GT_RAWIMAGE	= 2,
			GT_VIDEO	= 3,
			GT_AUDIO	= 4,
			GT_DOCUMENT	= 5,
			GT_TEXT		= 6,		// also playlists
			GT_OFFICE	= 7,		// text, table, slides, e-book
			GT_ARCHIVE	= 8
		};

		static Generic fromFileName(const QString &filename);
};
