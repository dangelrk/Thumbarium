// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "entryref.h"

#include <QList>
#include <QSet>

// What is to be refreshed of a medium, if not all of it. Only the numbers count: the job
// itself may give a folder or a file the name it has on the disk.
struct ScanPart {
	QList<EntryRef> folders;		// with everything below; "folder" is the one above
	QList<EntryRef> files;			// they are read again even if they did not change
	bool			all = false;	// everything else of the medium as well

	bool isEmpty() const { return all || (folders.isEmpty() && files.isEmpty()); }		// the whole medium
	void add(const ScanPart &other)
	{
		const auto merge = [](QList<EntryRef> &list, const QList<EntryRef> &more) {
			QSet<DataBase::Id> known;
			for(const EntryRef &one : std::as_const(list)) known << one.id;
			for(const EntryRef &one : more) if(!known.contains(one.id)) list << one;
		};
		all = isEmpty() || other.isEmpty();
		merge(folders, other.folders);
		merge(files, other.files);
		if(all) folders.clear();
	}
};
