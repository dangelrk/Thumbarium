// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "duplicates.h"

// Finds albums that are there more than once. An album is a folder with music, together with
// its folders "CD1", "CD2". Its name only suggests that two are the same: there are many
// "Greatest Hits". The tracks have to confirm it.
namespace Albums
{
	struct Track {
		QString key;			// its title, however it is written
		QString name;			// for people
		qint64	duration = 0;	// ms, 0: unknown
	};
	struct Album {
		QString		 key;			// of the album; empty: no name to go by
		QString		 artist;		// empty: unknown, or several
		QList<Track> tracks;		// empty: not read so far, then the names alone count
		int			 files	 = 0;
		bool		 lossless = false;
		int			 bitRate = 0;	// kbit/s
		qint64		 size	 = 0;
	};
	struct Copy {
		qsizetype		  album = 0;		// its place in the list
		Duplicates::Level level = Duplicates::Same;		// compared with the best one
		QStringList		  missing;			// other copies have these tracks
	};

	bool isDisc(const QString &folder);		// "CD1", belongs to the folder above
	// "album" and "artist" as the files say, if all say the same; otherwise the folder has to tell
	Album  named(const QString &folder, const QString &album, const QString &artist);
	Track  track(const QString &fileName, const QString &title, qint64 duration);
	bool   isLossless(const QString &codec);

	// The best copy of each album first
	QList<QList<Copy>> find(const QList<Album> &albums, const std::function<bool()> &stop = [] { return false; });
}
