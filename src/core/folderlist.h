// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "folderrecord.h"

#include <QList>

class FolderList : public QList<FolderRecord *>
{
	public:
		FolderList(DataBase *database) : mDB(database) {}
		~FolderList();

		void free();

		bool read(DataBase::Id parent);
		inline bool read(const FolderRecord &parent) { return read(parent.getId()); }
		inline bool read(const FolderRecord *parent) { return read(parent->getId()); }

	private:
		DataBase	*mDB;

};
