// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

// Comics: pictures in a ZIP file (.cbz) or in a RAR file (.cbr), one for each page.
// Many have the wrong name, so their content decides.
namespace ComicReader
{
	static constexpr quint64 MaxPage = 64 * 1024 * 1024;		// several are read at the same time

	struct Pages {
		int		  count = 0;
		qsizetype first = -1;		// its place in the list of names
	};
	// Which of these files are pages, and which one comes first
	Pages pages(const QStringList &names);

	bool isRar(const QByteArray &head);

	// Fill in the number of pages and return the file of the first one. Of a ZIP file only
	// its directory and this page are read.
	QByteArray readZip(QIODevice *device, MediaResult &result, const StopFunction &stop);

	// The first page of a RAR file as a small RAR file of its own. There is no directory in
	// it, but every file in it says how long it is: only that is read, and this page. In
	// a "solid" one a page may need what is in front of it.
	struct Excerpt {
		QByteArray data;				// empty: no page was found
		int		   pages	= 0;
		bool	   complete = false;	// read to the end, so the number is right
		bool	   locked	= false;	// even the names
		bool	   tooLarge = false;
	};
	// "large" is asked before it takes much memory, see ReadOptions
	Excerpt excerptRar(QIODevice *device, const StopFunction &stop, const std::function<bool()> &large = nullptr);
	static constexpr qint64 Large = 100LL * 1024 * 1024;

	// Used only in the helper process of DocumentReader, which can be ended at any time
	struct Unpacked {
		int		   pages  = 0;			// 0 without an error: there are none
		bool	   locked = false;		// with a password
		QByteArray first;
		QByteArray error;
	};
	Unpacked unpackRar(const QByteArray &data);

	// Makes the previews of the first page
	void show(QByteArray &page, MediaResult &result, const MediaSettings &settings, const StopFunction &stop, const ReadOptions &options);
}
