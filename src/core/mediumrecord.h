// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"

// Where a medium (a top level folder of the catalog) was read from
struct MediumRecord {
	DataBase::Id folder = 0;
	QString		 path;			// last known place, only a hint
	QString		 label;			// volume name
	QString		 serial;		// volume serial number or UUID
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
	bool isSameVolume(const MediumRecord &other) const;

	// where the medium is now, empty if it is not connected
	QString locate() const;
};
