// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "entryrecord.h"

#include <QList>

class EntryList : public QList<EntryRecord *>
{
	public:
		EntryList(DataBase *database) : mDB(database) {}
		~EntryList();

		void free();

		bool read(DataBase::Id folder);
		inline bool read(const FolderRecord &folder) { return read(folder.getId()); }
		inline bool read(const FolderRecord *folder) { return read(folder->getId()); }

	private:
		DataBase	*mDB;

};
