// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "subtitledetailrecord.h"

#include <QString>
#include <QVariant>
#include <QSqlQuery>

const QString SubtitleDetailRecord::mTableDefinition = "CREATE TABLE SubtitleDetail (id INTEGER PRIMARY KEY, entry INTEGER REFERENCES Entry (id) ON DELETE CASCADE ON UPDATE CASCADE NOT NULL, codec TEXT, language TEXT)";

void SubtitleDetailRecord::prepareFields(QSqlQuery &query) const
{
	query.bindValue(":ENTRY", mEntry);
	query.bindValue(":CODEC", mCodec);
	query.bindValue(":LANGUAGE", mLanguage);
}

void SubtitleDetailRecord::prepareInsertQuery(QSqlQuery &query) const
{
	query.prepare("INSERT INTO SubtitleDetail (entry, codec, language) VALUES (:ENTRY, :CODEC, :LANGUAGE)");
	prepareFields(query);
}

void SubtitleDetailRecord::prepareUpdateQuery(QSqlQuery &query) const
{
	query.prepare("UPDATE SubtitleDetail SET entry = :ENTRY, codec = :CODEC, language = :LANGUAGE WHERE id = :ID");
	prepareFields(query);
	query.bindValue(":ID", mId);
}

void SubtitleDetailRecord::prepareRemoveQuery(QSqlQuery &query) const
{
	query.prepare("DELETE FROM SubtitleDetail WHERE id = :ID");
	query.bindValue(":ID", mId);
}

void SubtitleDetailRecord::prepareFullSelectQueryByEntry(QSqlQuery &query, DataBase::Id entry)
{
	query.prepare("SELECT id, entry, codec, language FROM SubtitleDetail WHERE entry = :ENTRY");
	query.bindValue(":ENTRY", entry);
}

void SubtitleDetailRecord::prepareFullSelectQuery(QSqlQuery &query)
{
	query.prepare("SELECT id, entry, codec, language FROM SubtitleDetail ");
}

void SubtitleDetailRecord::prepareSelectQuery(QSqlQuery &query) const
{
	prepareFullSelectQuery(query);
}

void SubtitleDetailRecord::prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const
{
	query.prepare("SELECT id, entry, codec, language FROM SubtitleDetail WHERE id = :ID");
	query.bindValue(":ID", id);
}

void SubtitleDetailRecord::setFromQuery(QSqlQuery &query)
{
	mId		  = query.value(0).toLongLong();
	mEntry    = query.value(1).toLongLong();
	mCodec    = query.value(2).toString();
	mLanguage = query.value(3).toString();

	setIsNew(false);
	setIsChanged(false);
}

void SubtitleDetailRecord::clear()
{
	mId	     = 0;
	mEntry   = 0;
	mCodec.clear();
	mLanguage.clear();

	setIsNew(true);
	setIsChanged(false);
}
