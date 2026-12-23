// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "thumbnaillist.h"

#include <QSqlQuery>

ThumbnailList::~ThumbnailList()
{
	free();
}

void ThumbnailList::free()
{
	qDeleteAll(begin(), end());
	clear();
}

bool ThumbnailList::read(DataBase::Id entry)
{
	QSqlQuery        query = mDB->newQuery();
	ThumbnailRecord *rec;
	bool             res   = false;

	free();

	if(!mDB->isOpen()) return false;

	ThumbnailRecord::prepareFullSelectQueryByEntry(query, entry);

	if(!query.exec()) return false;

	res = true;
	while(query.next()) {
		rec = new ThumbnailRecord(mDB);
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
