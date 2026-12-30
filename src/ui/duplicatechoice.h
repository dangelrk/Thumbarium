// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

#include "foldermodel.h"

// Which films are compared with each other: everybody sorts them into folders of their
// own. Belongs to the program, not to the catalog, and is remembered for each of them.
struct DuplicateChoice {
	typedef QHash<DataBase::Id, bool> Folders;		// ticked or not, for all below as well

	Folders		folders;			// only where it changes
	QStringList exceptions;			// names of folders that are left out wherever they are
	bool		similar = false;	// also titles with typing errors
	bool		apart	= false;	// also those that were marked as different, to take that back

	DuplicateChoice();				// the default: all but series

	// Folders are remembered by the number of their medium and the path in it, as the
	// catalog gives its own numbers again
	static DuplicateChoice load(const QString &catalog, const FolderTree &tree);
	// Folders that are not in the tree stay remembered if their medium is not either
	void		save(const QString &catalog, const FolderTree &tree) const;
	static void forget(const QString &catalog);

	// The outermost folders with one of the names in "exceptions": what is directly in them is a series
	QList<int> series(const FolderTree &tree) const;		// nodes
	bool takes(const FolderTree &tree, DataBase::Id folder) const;
	// "ticked" for this folder and all below, except for the names that are left out
	void choose(const FolderTree &tree, DataBase::Id folder, bool ticked);

	bool operator==(const DuplicateChoice &other) const { return (folders == other.folders) && (exceptions == other.exceptions) && (similar == other.similar) && (apart == other.apart); }
};
