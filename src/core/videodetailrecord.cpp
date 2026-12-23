// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "videodetailrecord.h"

#include <QString>
#include <QVariant>
#include <QSqlQuery>

const QString VideoDetailRecord::mTableDefinition = "CREATE TABLE VideoDetail (id INTEGER PRIMARY KEY, entry INTEGER REFERENCES Entry (id) ON DELETE CASCADE ON UPDATE CASCADE NOT NULL, codec TEXT, runtime INTEGER, width INTEGER, height INTEGER)";

void VideoDetailRecord::prepareFields(QSqlQuery &query) const
{
	query.bindValue(":ENTRY", mEntry);
	query.bindValue(":CODEC", mCodec);
	query.bindValue(":RUNTIME", mRuntime);
	query.bindValue(":WIDTH", mWidth);
	query.bindValue(":HEIGHT", mHeight);
}

void VideoDetailRecord::prepareInsertQuery(QSqlQuery &query) const
{
	query.prepare("INSERT INTO VideoDetail (entry, codec, runtime, width, height) VALUES (:ENTRY, :CODEC, :RUNTIME, :WIDTH, :HEIGHT)");
	prepareFields(query);
}

void VideoDetailRecord::prepareUpdateQuery(QSqlQuery &query) const
{
	query.prepare("UPDATE VideoDetail SET entry = :ENTRY, codec = :CODEC, runtime = :RUNTIME, width = :WIDTH, height = :HEIGHT WHERE id = :ID");
	prepareFields(query);
	query.bindValue(":ID", mId);
}

void VideoDetailRecord::prepareRemoveQuery(QSqlQuery &query) const
{
	query.prepare("DELETE FROM VideoDetail WHERE id = :ID");
	query.bindValue(":ID", mId);
}

void VideoDetailRecord::prepareFullSelectQueryByEntry(QSqlQuery &query, DataBase::Id entry)
{
	query.prepare("SELECT id, entry, codec, runtime, width, height FROM VideoDetail WHERE entry = :ENTRY");
	query.bindValue(":ENTRY", entry);
}

void VideoDetailRecord::prepareFullSelectQuery(QSqlQuery &query)
{
	query.prepare("SELECT id, entry, codec, runtime, width, height FROM VideoDetail ");
}

void VideoDetailRecord::prepareSelectQuery(QSqlQuery &query) const
{
	prepareFullSelectQuery(query);
}

void VideoDetailRecord::prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const
{
	query.prepare("SELECT id, entry, codec, runtime, width, height FROM VideoDetail WHERE id = :ID");
	query.bindValue(":ID", id);
}

void VideoDetailRecord::setFromQuery(QSqlQuery &query)
{
	mId		 = query.value(0).toLongLong();
	mEntry   = query.value(1).toLongLong();
	mCodec   = query.value(2).toString();
	mRuntime = query.value(3).toInt();
	mWidth	 = query.value(4).toInt();
	mHeight  = query.value(5).toInt();

	setIsNew(false);
	setIsChanged(false);
}

void VideoDetailRecord::clear()
{
	mId	     = 0;
	mEntry   = 0;
	mRuntime = 0;
	mWidth	 = 0;
	mHeight  = 0;
	mCodec.clear();

	setIsNew(true);
	setIsChanged(false);
}
