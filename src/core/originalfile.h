// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QString>

#include <functional>

// The only place that changes files of the user. Nothing here ever replaces a file.
namespace OriginalFile
{
	// What is wrong with a new name, empty if nothing is. The rules of all systems at
	// once: the medium may be used on another one tomorrow.
	QString nameProblem(const QString &name);

	// the name as this system will show it afterwards
	QString storedName(const QString &name);

	// Within one folder or volume, never by copying. Fails if there is something at "to".
	bool rename(const QString &from, const QString &to, QString &error);

	// Into a helper file first, which then gets a free name: "a (2).jpg" if there is one
	// already. Returns the name in use, empty if it failed (or was stopped, without an error).
	QString copy(const QString &from, const QString &folder, const std::function<bool()> &stop, const std::function<void(qint64)> &copied, QString &error);

	// False: the system would delete it at once, or it is not known that it would not
	bool hasTrash(const QString &file, qint64 size);
	bool moveToTrash(const QString &file);
}
