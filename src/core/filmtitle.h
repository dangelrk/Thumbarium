// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "filmnaming.h"

#include <QString>
#include <QStringList>

// What the name of a film says: "Alien 3 UNCUT AC3 1080p (1992).mkv" is "Alien 3" of 1992.
// The rest is about this copy and only a hint, the file itself knows better.
struct FilmTitle {
	QString title;			// for people, without what is about the copy
	QString key;			// the same for all ways to write it; empty: the name has no title, or it comes from a camera
	int		year = 0;		// 0: unknown
	int		part = 0;		// of a film on several CDs

	enum Mark {
		Extended	 = 0x0001,
		DirectorsCut = 0x0002,
		FinalCut	 = 0x0004,
		Uncut		 = 0x0008,
		Unrated		 = 0x0010,
		Uncensored	 = 0x0020,
		Special		 = 0x0040,
		FanCut		 = 0x0080,
		Theatrical	 = 0x0100,
		Cut			 = 0x0200,
		Remastered	 = 0x0400,
		Imax		 = 0x0800,
		OpenMatte	 = 0x1000,
		ThreeD		 = 0x2000,
		LineDubbed	 = 0x4000,		// sound recorded in a cinema
		Recorded	 = 0x8000,		// from television or a tape
		Incomplete	 = 0x10000,
		Upscaled	 = 0x40000,		// more pixels, but not more to see
		Other		 = 0x20000,		// for another country, by a fan ...
		// these may be longer or shorter than others
		Versions	 = Extended | DirectorsCut | FinalCut | Uncut | Unrated | Uncensored | Special | FanCut | Theatrical | Cut | Other
	};
	int		marks = 0;		// however they are written
	int		lines = 0;		// 1080
	QString codec;			// as FFmpeg calls it, the same for "audio"
	QString audio;

	static FilmTitle of(const QString &fileName, const FilmNaming &naming = FilmNaming());
	static QString	 bare(const QString &fileName);		// without suffix, blanks instead of dots and underscores

	bool is(int mark) const { return (marks & mark) != 0; }
	static QStringList names(int marks);			// "Director's Cut", the same in all languages
	// If somebody looks for "dc" or "open-matte": the marks that are meant, 0 for any other text
	static int searched(const QString &text);

	static QString plain(const QString &text);		// any text as in "key": small letters, no accents or signs
	bool isNumber() const;		// "300" is a film, but "101" next to "102" is not
	static QString numbers(const QString &key);		// "rocky 2" and "rocky 3" are never similar
	static double similarity(const QString &key, const QString &other);
};
