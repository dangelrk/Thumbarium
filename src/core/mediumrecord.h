// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"

#include <optional>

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

	// A small hidden file in the folder that was read, with a number only this medium
	// has. A network drive has none of its own, or that of the share, whatever disk is
	// behind it; and a disk that moves from the computer to a server changes all else.
	QString mark;			// the number, empty if there is no such file
	QString markName;		// of the file
	bool	network = false;		// from fromPath() only

	static QString readMark(const QString &directory, const QString &name);
	// Never replaces a file. False if there is one, or the medium cannot be written.
	static bool	   writeMark(const QString &directory, const QString &name, const QString &mark);
	static bool	   removeMark(const QString &directory, const QString &name);		// only if it is one
	static QString newMark();
	// Two ways to the same folder, or a copy of it? Tried out with a small file that is
	// removed at once. Nothing if that cannot be written.
	static std::optional<bool> isSameFolder(const QString &one, const QString &two);
	// what the catalog keeps of it from now on
	void setMark(const QString &name, const QString &number);

	static const char *tableDefinition();

	bool load(DataBase *db, DataBase::Id folderId);
	bool save(DataBase *db) const;

	// describes the volume "directory" lies on
	static MediumRecord fromPath(const QString &directory, const QString &markName = QString());
	MediumRecord		at(const QString &directory) const { return fromPath(directory, markName); }	// to compare with this one
	bool isOptical() const;

	// is "other" (from fromPath()) the volume this medium was read from?
	Match match(const MediumRecord &other) const;
	// the same by the numbers (or that in the file) alone, Unsure if none can be compared
	Match matchSerials(const MediumRecord &other) const;

	// takes over what only other systems know about the same volume
	void addSerials(const MediumRecord &other);

	// Where the medium may be now, empty if it is not connected. The certain
	// places (a copied disk has the same number), or else all that could be it.
	// quick: trust the last place if the number is the same, without looking for copies.
	QList<Place> locate(bool quick = false) const;
	// the same, but every folder only once, whatever ways lead to it
	QList<Place> locateOnce() const;
	// not a network drive, and not a letter that only stands for a folder
	static bool isReal(const QString &path);

	static System thisSystem();
};
