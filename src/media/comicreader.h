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
