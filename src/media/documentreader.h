// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

// PDF files and fonts through MuPDF, comics in RAR files through libarchive. There are files that keep it busy for hours, take all
// memory or crash it, so it works in a process of its own: the program starts
// itself with a special argument, and can end that process at any time. The file
// goes there and the picture comes back through pipes, never through the disk.
namespace DocumentReader
{
	// Fills in number and size of the pages, title and author and returns the
	// first page as a picture, its longest side as long as the settings say
	// main() has to ask this first, before there is a QApplication
	bool isHelper(int argc, char *argv[]);
	int	 help();

	QImage read(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop);

	// The file of the first page of a comic, see ComicReader
	QByteArray readComic(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop);

	// Both pictures of a font, and what it says about itself
	void readFont(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop);
}
