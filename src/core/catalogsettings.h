// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"
#include "filetype.h"
#include "filmnaming.h"
#include "mediareader.h"

#include <QHash>
#include <QStringList>

#include <optional>

// Settings of a catalog: which files go into it, and for every type of file how
// large its previews are and which details people want to enter.
//
// A value of a suffix ("mkv") goes before that of its group (films), and that
// before the default.
class CatalogSettings
{
	Q_DECLARE_TR_FUNCTIONS(CatalogSettings)

	public:
		// what is not set is inherited
		struct Values {
			std::optional<int> thumbSize, previewSize, frameSize, framesPerVideo, quality;
			std::optional<QStringList> fields;

			bool isEmpty() const { return !thumbSize && !previewSize && !frameSize && !framesPerVideo && !quality && !fields; }
			bool operator==(const Values &other) const;
		};

		// what makes a difference for a type of file
		enum Use {
			Thumb	= 1,
			Preview = 2,
			Frames	= 4,
			Quality = 8
		};
		static int uses(FileType::Generic group);
		// What becomes of a file that was read with the settings "before". Both is possible:
		// smaller pictures can be made from those in the catalog, for others it is read again.
		enum Change {
			Smaller = 1,		// or fewer, or of less quality
			Larger	= 2
		};
		// "chosen": somebody picked the pictures of this film, so their number stays
		int changes(const CatalogSettings &before, const QString &filename, FileType::Generic type, bool chosen = false) const;
		// Files read with the other settings look the same
		bool looksSame(const CatalogSettings &other, const QString &filename, FileType::Generic type) const;

		static QStringList tableDefinitions();

		bool load(DataBase *db);
		bool save(DataBase *db) const;		// in a transaction of its own, unless there is one
		void fillIn();						// usual details for a new catalog, in the language of the user

		// "type" is what is in the file, which may be something else than its name says
		MediaSettings media(const QString &filename, FileType::Generic type) const;
		MediaSettings media(FileType::Generic group) const { return media(QString(), group); }
		QStringList	  fields(const QString &filename, FileType::Generic type) const;
		static MediaSettings defaults(FileType::Generic group);

		static QString key(FileType::Generic group) { return QString::number(static_cast<int>(group)); }
		Values		   values(const QString &key) const { return mValues.value(key); }		// of a group or a suffix
		void		   setValues(const QString &key, const Values &values);

		const TypeSelection &selection() const { return mSelection; }
		void				 setSelection(const TypeSelection &selection) { mSelection = selection; }

		// Of a medium: its own one, or none if it has that of the catalog. Whoever
		// changes one has to say so: the media concerned are not complete any more.
		static std::optional<TypeSelection> ownSelection(DataBase *db, DataBase::Id medium);
		static bool							setOwnSelection(DataBase *db, DataBase::Id medium, const std::optional<TypeSelection> &selection);
		static bool							selectionChanged(DataBase *db, DataBase::Id medium = 0);		// 0: all without an own one

		// The file by which a medium is recognized, see MediumRecord
		enum Marks {
			NoMarks		= 0,
			NeededMarks = 1,		// network drives, and drives without a serial number
			AllMarks	= 2
		};
		Marks		   marks() const { return mMarks; }
		void		   setMarks(Marks marks) { mMarks = marks; }
		static QString defaultMarkName() { return ".thumbarium-id"; }
		const QString &markName() const { return mMarkName; }
		void		   setMarkName(const QString &name) { mMarkName = name.trimmed().isEmpty() ? defaultMarkName() : name; }		// empty: the default

		// Comes with the settings, but is written by FilmRecord::setNaming() only
		const FilmNaming &naming() const { return mNaming; }
		void			  setNaming(const FilmNaming &naming) { mNaming = naming; }

	private:
		FilmNaming			   mNaming;
		Marks				   mMarks	 = AllMarks;		// disks move between computers and servers
		QString				   mMarkName = defaultMarkName();
		QHash<QString, Values> mValues;
		TypeSelection		   mSelection;
};
