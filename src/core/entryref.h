// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"

// A file as somebody saw it in the catalog. SQLite gives numbers of removed files
// again, so whoever changes something later has to look whether it is still the same.
struct EntryRef {
	DataBase::Id id		= 0;
	DataBase::Id folder = 0;
	QString		 name;

	// to be called in the transaction that writes; false: the catalog cannot be read
	bool check(DataBase *db, bool &same) const
	{
		QSqlQuery query = db->newQuery();

		query.prepare("SELECT 1 FROM Entry WHERE id = ? AND folder = ? AND filename = ?");
		query.addBindValue(id);
		query.addBindValue(folder);
		query.addBindValue(name);
		if(!query.exec()) return false;
		same = query.next();
		return true;
	}
};
