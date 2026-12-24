// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"
#include "mediareader.h"

// Technical data of a photo, film or document, one row per entry
struct EntryDetail {
	int		width	   = 0;
	int		height	   = 0;
	QString codec;
	qint64	durationMs = 0;
	double	frameRate  = 0.0;
	QString audio;
	QString subtitles;
	QString taken;
	QString camera;
	std::optional<double> latitude;
	std::optional<double> longitude;
	int		pages	   = 0;
	int		pageWidth  = 0;		// mm
	int		pageHeight = 0;
	QString title;
	QString author;		// or artist
	QString album;
	int		bitRate = 0;	// kbit/s
	QString info;			// year and genre, first lines of a text, content of an archive
	DataBase::Id cover = 0;	// the file whose picture this one has as well, often itself
	bool	damaged	   = false;		// the encrypted part cannot be opened

	// title, author and album out of the encrypted part
	static QStringList names(const DataBase *db, DataBase::Id entry, const QByteArray &sealed);

	static const char *tableDefinition();
	static QStringList additions();		// since the first version of the catalog

	static bool save(DataBase *db, DataBase::Id entry, const MediaResult &result, DataBase::Id cover = 0);
	bool		load(DataBase *db, DataBase::Id entry);
};
