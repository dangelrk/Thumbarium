// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "entryref.h"

#include <QList>
#include <QSet>

// What is to be refreshed of a medium, if not all of it
struct ScanPart {
	QList<EntryRef> folders;	// with everything below; "folder" is the one above
	QList<EntryRef> files;		// they are read again even if they did not change

	bool isEmpty() const { return folders.isEmpty() && files.isEmpty(); }
	void add(const ScanPart &other)
	{
		const auto merge = [](QList<EntryRef> &list, const QList<EntryRef> &more) {
			QSet<DataBase::Id> known;
			for(const EntryRef &one : std::as_const(list)) known << one.id;
			for(const EntryRef &one : more) if(!known.contains(one.id)) list << one;
		};
		merge(folders, other.folders);
		merge(files, other.files);
	}
};
