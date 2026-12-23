// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "folderlist.h"

#include <QDebug>
#include <QSqlQuery>

FolderList::~FolderList()
{
	free();
}

void FolderList::free()
{
	qDeleteAll(begin(), end());
	clear();
}

bool FolderList::read(DataBase::Id parent)
{
	QSqlQuery     query = mDB->newQuery();
	FolderRecord *rec;
	bool          res   = false;

	free();

	if(!mDB->isOpen()) return false;

	FolderRecord::prepareFullSelectQueryByParent(query, parent);

	if(!query.exec()) return false;

	res = true;
	while(query.next()) {
		rec = new FolderRecord(mDB);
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
