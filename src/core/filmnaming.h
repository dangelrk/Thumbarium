// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

// How the owner of a catalog names films, where FilmTitle alone would guess wrong.
// "{title} ({year}) {rest}": what is in the title then stays in it, even if it looks like a tag.
class FilmNaming
{
	public:
		struct Parts {
			QString title;
			QString rest;
			int		year	= 0;
			bool	hasRest = false;		// the pattern has a place for it, so the title has no tags
		};

		FilmNaming() = default;
		FilmNaming(const QStringList &patterns, const QStringList &words);

		const QStringList &patterns() const { return mPatterns; }
		const QStringList &words() const { return mWords; }		// never belong to a title
		bool isEmpty() const { return mPatterns.isEmpty() && mWords.isEmpty(); }
		bool operator==(const FilmNaming &other) const { return (mPatterns == other.mPatterns) && (mWords == other.mWords); }
		int	 number() const;		// another one for other rules, 0 if it is empty

		// "name" without its suffix. The first pattern that fits counts.
		bool match(const QString &name, Parts &parts) const;
		const QRegularExpression &wordPattern() const { return mWordPattern; }		// nothing in it if there are none

		// the place of the first line that is no pattern, -1: all are fine
		static int wrong(const QStringList &patterns);

	private:
		QStringList				  mPatterns;
		QStringList				  mWords;
		QList<QRegularExpression> mCompiled;
		QRegularExpression		  mWordPattern;
};
