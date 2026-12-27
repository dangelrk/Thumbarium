// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "entryref.h"

#include <QList>
#include <QStringList>

#include <functional>

// Before originals of duplicate films are deleted: is there really another copy that stays?
// The catalog alone cannot tell. The same file may be in it twice, by way of two media, and
// a copy that was interrupted has the size and the beginning of the good one.
namespace CopyCheck
{
	struct File {
		EntryRef ref;
		int		 group	= 0;
		bool	 remove = false;
		bool	 apart	= false;		// somebody says it is another film
	};
	struct Result {
		QStringList lost;		// nothing certain would be left of these
		QStringList away;		// there is a copy, but its medium is not connected
	};

	// Takes a while, not for the main thread. False: stopped, or the catalog cannot be read.
	bool run(DataBase *db, const QList<File> &files, Result &result, const std::function<bool()> &stop = [] { return false; });
}
