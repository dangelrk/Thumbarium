// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QString>

// What the name of a film says: "Alien 3 UNCUT AC3 1080p (1992).mkv" is "Alien 3" of 1992.
// The rest is about this copy and only a hint, the file itself knows better.
struct FilmTitle {
	QString title;			// for people, without what is about the copy
	QString key;			// the same for all ways to write it; empty: the name has no title
	int		year = 0;		// 0: unknown
	int		part = 0;		// of a film on several CDs

	bool	threeD	   = false;
	bool	edition	   = false;		// uncut, extended, remastered ...
	bool	cut		   = false;
	bool	lineDubbed = false;		// sound recorded in a cinema
	bool	recorded   = false;		// from television or a tape, or copied badly
	bool	incomplete = false;
	int		lines	   = 0;			// 1080
	QString codec;					// as FFmpeg calls it, the same for "audio"
	QString audio;

	static FilmTitle of(const QString &fileName);

	bool isNumber() const;		// "300" is a film, but "101" next to "102" is not

	// 0..1. Titles with different numbers are different films, however similar they look.
	static double similarity(const QString &key, const QString &other);
};
