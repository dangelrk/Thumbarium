// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "imagedetailrecord.h"

#include <QString>
#include <QVariant>
#include <QSqlQuery>

const QString ImageDetailRecord::mTableDefinition = "CREATE TABLE ImageDetail (id INTEGER PRIMARY KEY, entry INTEGER REFERENCES Entry (id) ON DELETE CASCADE ON UPDATE CASCADE NOT NULL, codec TEXT, width INTEGER, height INTEGER)";

void ImageDetailRecord::prepareFields(QSqlQuery &query) const
{
	query.bindValue(":ENTRY", mEntry);
	query.bindValue(":CODEC", mCodec);
	query.bindValue(":WIDTH", mWidth);
	query.bindValue(":HEIGHT", mHeight);
}

void ImageDetailRecord::prepareInsertQuery(QSqlQuery &query) const
{
	query.prepare("INSERT INTO ImageDetail (entry, codec, width, height) VALUES (:ENTRY, :CODEC, :WIDTH, :HEIGHT)");
	prepareFields(query);
}

void ImageDetailRecord::prepareUpdateQuery(QSqlQuery &query) const
{
	query.prepare("UPDATE ImageDetail SET entry = :ENTRY, codec = :CODEC, width = :WIDTH, height = :HEIGHT WHERE id = :ID");
	prepareFields(query);
	query.bindValue(":ID", mId);
}

void ImageDetailRecord::prepareRemoveQuery(QSqlQuery &query) const
{
	query.prepare("DELETE FROM ImageDetail WHERE id = :ID");
	query.bindValue(":ID", mId);
}

void ImageDetailRecord::prepareFullSelectQueryByEntry(QSqlQuery &query, DataBase::Id entry)
{
	query.prepare("SELECT id, entry, codec, width, height FROM ImageDetail WHERE entry = :ENTRY");
	query.bindValue(":ENTRY", entry);
}

void ImageDetailRecord::prepareFullSelectQuery(QSqlQuery &query)
{
	query.prepare("SELECT id, entry, codec, width, height FROM ImageDetail ");
}

void ImageDetailRecord::prepareSelectQuery(QSqlQuery &query) const
{
	prepareFullSelectQuery(query);
}

void ImageDetailRecord::prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const
{
	query.prepare("SELECT id, entry, codec, width, height FROM ImageDetail WHERE id = :ID");
	query.bindValue(":ID", id);
}

void ImageDetailRecord::setFromQuery(QSqlQuery &query)
{
	mId		 = query.value(0).toLongLong();
	mEntry   = query.value(1).toLongLong();
	mCodec   = query.value(2).toString();
	mWidth	 = query.value(3).toInt();
	mHeight  = query.value(4).toInt();

	setIsNew(false);
	setIsChanged(false);
}

void ImageDetailRecord::clear()
{
	mId	     = 0;
	mEntry   = 0;
	mWidth	 = 0;
	mHeight  = 0;
	mCodec.clear();

	setIsNew(true);
	setIsChanged(false);
}
