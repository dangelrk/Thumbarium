// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "entrylist.h"

#include <QSqlQuery>

EntryList::~EntryList()
{
	free();
}

void EntryList::free()
{
	qDeleteAll(begin(), end());
	clear();
}

bool EntryList::read(DataBase::Id folder)
{
	QSqlQuery    query = mDB->newQuery();
	EntryRecord *rec;
	bool         res   = false;

	free();

	if(!mDB->isOpen()) return false;

	EntryRecord::prepareFullSelectQueryByFolder(query, folder);

	if(!query.exec()) return false;

	res = true;
	while(query.next()) {
		rec = new EntryRecord(mDB);
		if(rec == nullptr) {
			res = false;
			free();
			break;
		}

		rec->setFromQuery(query);
		append(rec);
	}
	query.finish();

	return res;
}
