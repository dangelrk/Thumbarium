// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "recordbase.h"

#include <QVariant>

bool RecordBase::load(DataBase::Id id)
{
	QSqlQuery query = mDB->newQuery();
	bool      res   = false;

	if(!mDB->isOpen()) return false;

	prepareSelectQuery(query, id);

	if(!query.exec()) return false;

	if(query.next()) {
		setFromQuery(query);
		res = true;
	}
	query.finish();

	return res;
}

bool RecordBase::save()
{
	QSqlQuery query = mDB->newQuery();
	bool      res   = false;
	bool	  ownTA = false;

	if(!mDB->isOpen()) return false;
	if(!isChanged()) return true;

	if(!mDB->transactionActive()) {
		if(!mDB->beginTransaction()) return false;
		ownTA = true;
	}

	if(isNew()) {
		prepareInsertQuery(query);
	} else {
		prepareUpdateQuery(query);
	}

	if(query.exec()) {
		if(isNew()) {
			setNewId(query.lastInsertId().toLongLong());
		}
		if(ownTA) res = mDB->commit();
		else      res = true;
	} else {
		if(ownTA) mDB->rollback();
		return false;
	}

	if(!res) {
		if(ownTA) mDB->rollback();		// or the catalog stays locked for all others
		return false;
	}

	setIsNew(false);
	setIsChanged(false);

	return true;
}

bool RecordBase::remove()
{
	QSqlQuery query = mDB->newQuery();
	bool      res   = false;
	bool	  ownTA = false;

	if(!mDB->isOpen()) return false;

	if(!mDB->transactionActive()) {
		if(!mDB->beginTransaction()) return false;
		ownTA = true;
	}

	prepareRemoveQuery(query);

	if(query.exec()) {
		if(ownTA) res = mDB->commit();
		else      res = true;
	} else {
		if(ownTA) mDB->rollback();
		return false;
	}

	if(!res) {
		if(ownTA) mDB->rollback();		// or the catalog stays locked for all others
		return false;
	}

	setIsNew(true);
	setIsChanged(true);

	return true;
}
