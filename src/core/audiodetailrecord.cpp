// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "audiodetailrecord.h"

#include <QString>
#include <QVariant>
#include <QSqlQuery>

const QString AudioDetailRecord::mTableDefinition = "CREATE TABLE AudioDetail (id INTEGER PRIMARY KEY, entry INTEGER REFERENCES Entry (id) ON DELETE CASCADE ON UPDATE CASCADE NOT NULL, codec TEXT, runtime INTEGER, language TEXT)";

void AudioDetailRecord::prepareFields(QSqlQuery &query) const
{
	query.bindValue(":ENTRY", mEntry);
	query.bindValue(":CODEC", mCodec);
	query.bindValue(":RUNTIME", mRuntime);
	query.bindValue(":LANGUAGE", mLanguage);
}

void AudioDetailRecord::prepareInsertQuery(QSqlQuery &query) const
{
	query.prepare("INSERT INTO AudioDetail (entry, codec, runtime, language) VALUES (:ENTRY, :CODEC, :RUNTIME, :LANGUAGE)");
	prepareFields(query);
}

void AudioDetailRecord::prepareUpdateQuery(QSqlQuery &query) const
{
	query.prepare("UPDATE AudioDetail SET entry = :ENTRY, codec = :CODEC, runtime = :RUNTIME, language = :LANGUAGE WHERE id = :ID");
	prepareFields(query);
	query.bindValue(":ID", mId);
}

void AudioDetailRecord::prepareRemoveQuery(QSqlQuery &query) const
{
	query.prepare("DELETE FROM AudioDetail WHERE id = :ID");
	query.bindValue(":ID", mId);
}

void AudioDetailRecord::prepareFullSelectQueryByEntry(QSqlQuery &query, DataBase::Id entry)
{
	query.prepare("SELECT id, entry, codec, runtime, language FROM AudioDetail WHERE entry = :ENTRY");
	query.bindValue(":ENTRY", entry);
}

void AudioDetailRecord::prepareFullSelectQuery(QSqlQuery &query)
{
	query.prepare("SELECT id, entry, codec, runtime, language FROM AudioDetail ");
}

void AudioDetailRecord::prepareSelectQuery(QSqlQuery &query) const
{
	prepareFullSelectQuery(query);
}

void AudioDetailRecord::prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const
{
	query.prepare("SELECT id, entry, codec, runtime, language FROM AudioDetail WHERE id = :ID");
	query.bindValue(":ID", id);
}

void AudioDetailRecord::setFromQuery(QSqlQuery &query)
{
	mId		  = query.value(0).toLongLong();
	mEntry    = query.value(1).toLongLong();
	mCodec    = query.value(2).toString();
	mRuntime  = query.value(3).toInt();
	mLanguage = query.value(4).toString();

	setIsNew(false);
	setIsChanged(false);
}

void AudioDetailRecord::clear()
{
	mId	     = 0;
	mEntry   = 0;
	mRuntime = 0;
	mCodec.clear();
	mLanguage.clear();

	setIsNew(true);
	setIsChanged(false);
}
