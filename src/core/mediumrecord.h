// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"

// Where a medium (a top level folder of the catalog) was read from
struct MediumRecord {
	// Every system tells another serial number for the same volume, but the
	// catalog is used on all of them: it keeps one for each
	enum System {
		Windows,
		MacOS,
		Linux,
		SystemCount
	};
	enum Match {
		Different,
		Unsure,			// name and size fit, only the content can tell
		Same
	};
	struct Place {
		QString path;
		Match	match = Different;
	};

	DataBase::Id folder = 0;
	QString		 path;			// last known place, only a hint
	QString		 label;			// volume name
	QString		 serials[SystemCount];		// volume serial number or UUID
	QString		 fileSystem;
	qint64		 size = 0;		// of the whole volume
	QString		 subPath;		// scanned folder, relative to the volume
	qint64		 scanned = 0;	// seconds since 1970, UTC

	static const char *tableDefinition();

	bool load(DataBase *db, DataBase::Id folderId);
	bool save(DataBase *db) const;

	// describes the volume "directory" lies on
	static MediumRecord fromPath(const QString &directory);
	bool isOptical() const;

	// is "other" (from fromPath()) the volume this medium was read from?
	Match match(const MediumRecord &other) const;
	// the same by the numbers alone, Unsure if none can be compared
	Match matchSerials(const MediumRecord &other) const;

	// takes over what only other systems know about the same volume
	void addSerials(const MediumRecord &other);

	// Where the medium may be now, empty if it is not connected. The certain
	// places (a copied disk has the same number), or else all that could be it.
	// quick: trust the last place if the number is the same, without looking for copies.
	QList<Place> locate(bool quick = false) const;
	// not a network drive, and not a letter that only stands for a folder
	static bool isReal(const QString &path);

	static System thisSystem();
};
