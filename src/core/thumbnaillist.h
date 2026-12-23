// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "thumbnailrecord.h"
#include "entryrecord.h"

#include <QList>

class ThumbnailList : public QList<ThumbnailRecord *>
{
	public:
		ThumbnailList(DataBase *database) : mDB(database) {}
		~ThumbnailList();

		void free();

		bool read(DataBase::Id entry);
		inline bool read(const EntryRecord &entry) { return read(entry.getId()); }
		inline bool read(const EntryRecord *entry) { return read(entry->getId()); }

	private:
		DataBase	*mDB;

};
