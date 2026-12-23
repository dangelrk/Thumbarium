// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "thumbnailrecord.h"

#include <QString>
#include <QVariant>
#include <QSqlQuery>

const QString ThumbnailRecord::mTableDefinition = "CREATE TABLE Thumbnail (id INTEGER PRIMARY KEY, entry INTEGER NOT NULL REFERENCES Entry (id) ON DELETE CASCADE ON UPDATE CASCADE, image BLOB NOT NULL)";

void ThumbnailRecord::prepareFields(QSqlQuery &query) const
{
	query.bindValue(":ENTRY", mEntry);
	query.bindValue(":IMAGE", mImageData);
}

void ThumbnailRecord::prepareInsertQuery(QSqlQuery &query) const
{
	query.prepare("INSERT INTO Thumbnail (entry, image) VALUES (:ENTRY, :IMAGE)");
	prepareFields(query);
}

void ThumbnailRecord::prepareUpdateQuery(QSqlQuery &query) const
{
	query.prepare("UPDATE Thumbnail SET entry = :ENTRY, image = :IMAGE WHERE id = :ID");
	prepareFields(query);
	query.bindValue(":ID", mId);
}

void ThumbnailRecord::prepareRemoveQuery(QSqlQuery &query) const
{
	query.prepare("DELETE FROM Thumbnail WHERE id = :ID");
	query.bindValue(":ID", mId);
}

void ThumbnailRecord::prepareFullSelectQueryByEntry(QSqlQuery &query, DataBase::Id entry, int count)
{
	if(count == -1) {
		query.prepare("SELECT id, entry, image FROM Thumbnail WHERE entry = :ENTRY");
	} else {
		query.prepare("SELECT id, entry, image FROM Thumbnail WHERE entry = :ENTRY LIMIT :COUNT");
		query.bindValue(":COUNT", count);
	}
	query.bindValue(":ENTRY", entry);
}

void ThumbnailRecord::prepareFullSelectQuery(QSqlQuery &query)
{
	query.prepare("SELECT id, entry, image FROM Thumbnail");
}

void ThumbnailRecord::prepareSelectQuery(QSqlQuery &query) const
{
	prepareFullSelectQuery(query);
}

void ThumbnailRecord::prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const
{
	query.prepare("SELECT id, entry, image FROM Thumbnail WHERE id = :ID");
	query.bindValue(":ID", id);
}

void ThumbnailRecord::setFromQuery(QSqlQuery &query)
{
	mId	       = query.value(0).toLongLong();
	mEntry     = query.value(1).toLongLong();
	mImageData = query.value(2).toByteArray();

	setIsNew(false);
	setIsChanged(false);
}

QImage *ThumbnailRecord::getImage() const
{
	if(mImageData.size() == 0) return nullptr;

	QImage *image = new QImage();
	if(image == nullptr) return nullptr;

	if(image->loadFromData(mImageData)) {
		return image;
	} else {
		delete image;
	}

	return nullptr;
}

void ThumbnailRecord::clear()
{
	mId	   = 0;
	mEntry = 0;
	mImageData.clear();

	setIsNew(true);
	setIsChanged(false);
}

bool ThumbnailRecord::loadByEntry(DataBase::Id entry)
{
	QSqlQuery query = mDB->newQuery();
	bool      res   = false;

	if(!mDB->isOpen()) return false;

	prepareFullSelectQueryByEntry(query, entry, 1);

	if(!query.exec()) return false;

	if(query.next()) {
		setFromQuery(query);
		res = true;
	}
	query.finish();

	return res;
}
