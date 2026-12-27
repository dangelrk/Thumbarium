// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "duplicates.h"

// Finds series that are there more than once. Only the name of their folder tells: files and
// seasons are called the same everywhere. One copy may have what the other lacks, so the
// episodes are compared as well, as far as their names have numbers.
namespace Series
{
	struct Show {
		QString	   name;			// of the folder
		FilmTitle  title;
		int		   files	= 0;
		int		   numbered = 0;	// files whose name tells the episode
		QSet<int>  episodes;		// see episodesOf()
		qint64	   size		= 0;
		int		   width	= 0;	// of most of them
		int		   height	= 0;
		QString	   codec;
	};
	struct Copy {
		qsizetype		  show	= 0;		// its place in the list
		Duplicates::Level level = Duplicates::Same;		// compared with the best one
		QList<int>		  missing;			// other copies have these episodes
	};

	FilmTitle titleOf(const QString &folder);
	int seasonOf(const QString &folder);		// "S2", "2. Staffel" ..., -1: none
	// Season and episode in one number. "season" is that of the folder the file is in.
	// Empty: the name does not tell. Some files have several.
	QList<int> episodesOf(const QString &fileName, int season = -1);
	QString	   nameOf(int episode);			// "S02E04", or "E12" without a season

	// The best copy of each series first
	QList<QList<Copy>> find(const QList<Show> &shows, bool similar = false, const std::function<bool()> &stop = [] { return false; });
}
