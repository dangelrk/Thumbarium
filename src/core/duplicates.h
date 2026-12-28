// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "filmtitle.h"

#include <QByteArray>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>

// Finds films that are there more than once. Nothing is stored: whoever has lost its last
// partner is no longer found the next time.
namespace Duplicates
{
	struct Film {
		QString	   name;
		QString	   folder;			// "Video 1/Movies/A", with its medium
		FilmTitle  title;			// of its name
		bool	   episode	= false;	// a number for a name, as the others in its folder: no title
		QByteArray fingerprint;		// may be empty, as all below may be unknown
		qint64	   size		= 0;
		qint64	   duration = 0;	// ms
		int		   width	= 0;
		int		   height	= 0;
		QString	   codec;			// as FFmpeg calls it
		QString	   audio;			// codec of the track that counts
		bool	   foreign	= false;	// has no sound in the chosen language
		bool	   failed	= false;	// cannot be read
	};

	enum Level : unsigned char {
		Different,
		Possible,		// a similar title, or another length or year
		Likely,			// the length or the year of one is unknown
		Certain,		// title, year and length
		Same			// the same file, whatever it is called
	};

	struct Copy {
		qsizetype film	= 0;		// its place in the list
		Level	  level = Same;		// compared with the best one, never Different
		bool	  unsure = false;	// nothing to be selected by itself
	};
	struct Group {
		QString		title;
		QList<Copy> copies;			// the best one first, at least two
		Level		level = Same;	// the lowest one
	};

	// 1 for SD to 6 for 8K, 0: unknown. "lines" is what the name says, only if nothing else is known.
	int resolution(int width, int height, int lines);

	// Both have the same title, or a similar one
	Level compare(const Film &a, const Film &b);

	// "similar": also titles with typing errors, always Possible
	// Those of these titles that are like another one, to load only their films
	QSet<QString> alike(const QStringList &keys, const std::function<bool()> &stop = [] { return false; });

	// "apart": places of two that are never in the same group
	typedef QList<std::pair<qsizetype, qsizetype>> Pairs;
	QList<Group> find(const QList<Film> &films, bool similar = false, const Pairs &apart = {}, const std::function<bool()> &stop = [] { return false; });

	// Names of folders with series, whose files are called the same everywhere
	QStringList usualExceptions();
}
