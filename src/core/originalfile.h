// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QHash>
#include <QString>

#include <functional>

// The only place that changes files of the user. Nothing here ever replaces a file.
namespace OriginalFile
{
	// What is wrong with a new name, empty if nothing is. The rules of all systems at
	// once: the medium may be used on another one tomorrow.
	QString nameProblem(const QString &name);
	// ... of an original: some names are left out when a medium is read
	QString originalProblem(const QString &name);

	// the name as this system will show it afterwards
	QString storedName(const QString &name);

	// Within one folder or volume, never by copying. Fails if there is something at "to".
	// Two ways to one file, by way of a link or another drive letter. If the system cannot tell, they are.
	bool isSameFile(const QString &one, const QString &other);
	bool rename(const QString &from, const QString &to, QString &error);

	// Into a helper file first, which then gets a free name: "a (2).jpg" if there is one
	// already. Returns the name in use, empty if it failed (or was stopped, without an error).
	QString copy(const QString &from, const QString &folder, const std::function<bool()> &stop, const std::function<void(qint64)> &copied, QString &error);

	// False: the system would delete it at once, or it is not known that it would not,
	// or that it would throw away older files for it. "rooms" remembers what each bin can
	// still take, one list for all files of a job.
	bool hasTrash(const QString &file, qint64 size, QHash<QString, qint64> &rooms);
	bool moveToTrash(const QString &file);
}
