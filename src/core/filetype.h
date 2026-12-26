// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

class FileType
{
	public:
		// stored in the catalog, never renumber
		enum Generic {
			GT_UNKNOWN	= 0,
			GT_IMAGE	= 1,
			GT_RAWIMAGE	= 2,
			GT_VIDEO	= 3,
			GT_AUDIO	= 4,
			GT_DOCUMENT	= 5,
			GT_TEXT		= 6,		// also playlists
			GT_OFFICE	= 7,		// text, table, slides, e-book
			GT_ARCHIVE	= 8,
			GT_FONT		= 9,
			GT_COMIC	= 10		// pictures in a ZIP or RAR file
		};

		static Generic fromFileName(const QString &filename);

		// "jpg", empty if the name has none
		static QString suffix(const QString &filename);
		static Generic fromSuffix(const QString &suffix);

		static const QList<Generic> &groups();				// all that can be read, in the order to show them
		static const QStringList	&suffixes(Generic group);
		static QString				 name(Generic group);		// "Photos", for the user
};

// Which files go into the catalog. Nothing is in it unless it was chosen.
class TypeSelection
{
	public:
		TypeSelection() = default;

		static TypeSelection fromText(const QString &text);
		QString				 toText() const;		// as it is stored in the catalog
		static TypeSelection all();

		bool contains(const QString &filename) const;
		// Its content is to be read. Of all others the catalog only has the name.
		bool reads(const QString &filename) const;
		bool isEmpty() const { return mSuffixes.isEmpty() && !mOthers && !mUnnamed; }

		const QSet<QString> &suffixes() const { return mSuffixes; }
		void setSuffixes(const QSet<QString> &suffixes) { mSuffixes = suffixes; }
		void add(FileType::Generic group);

		// all files of types that are in none of the groups
		bool others() const { return mOthers; }
		void setOthers(bool others) { mOthers = others; }

		// files without a suffix, their content tells what they are
		bool unnamed() const { return mUnnamed; }
		void setUnnamed(bool unnamed) { mUnnamed = unnamed; }

		bool operator==(const TypeSelection &other) const { return (mSuffixes == other.mSuffixes) && (mOthers == other.mOthers) && (mUnnamed == other.mUnnamed); }
		bool operator!=(const TypeSelection &other) const { return !(*this == other); }

	private:
		QSet<QString> mSuffixes;
		bool		  mOthers  = false;
		bool		  mUnnamed = false;
};
