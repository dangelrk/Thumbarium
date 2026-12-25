// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

// The content of one folder, read in a single pass. Qt would ask for every file
// again, and does not tell an empty folder from an unreadable one.
struct FolderListing {
	struct File {
		QString name;
		qint64	size	 = 0;
		qint64	modified = 0;		// seconds since 1970, UTC
	};

	QStringList folders;			// without links, they could lead out of the medium or in circles
	QList<File> files;
	bool		vanished = false;	// files went away in between, perhaps with the whole drive
	bool		complete = false;	// false: unreadable, or the drive gave up in the middle

	// The same file as before? FAT stores the time in steps of two seconds, and as local
	// time: it moves by whole hours with daylight saving time or on another system.
	static bool isSame(qint64 size, qint64 modified, const File &file);

	// Windows itself leaves out dots at the end of a name, other systems do not. Whoever
	// opens "a.txt." there gets "a.txt", another file. Spaces alone do no harm. For a name
	// or a whole path.
	static bool isReachable(const QString &path);

	// What operating systems and this program leave on a medium: read() leaves it out
	static bool isIgnored(const QString &name);

	// QDir::filePath() takes a name that begins with a colon for something inside the
	// program. On a Mac such names are easily made, by typing a slash.
	static QString filePath(const QString &folder, const QString &name) { return folder.endsWith('/') ? folder + name : folder + '/' + name; }

	static FolderListing read(const QString &path, const std::function<bool()> &stop);
};
