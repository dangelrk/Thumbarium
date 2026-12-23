// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "entryrecord.h"

#include <QString>
#include <QVariant>
#include <QSqlQuery>

const QString EntryRecord::mTableDefinition = "CREATE TABLE Entry (id INTEGER PRIMARY KEY, filename TEXT NOT NULL ON CONFLICT FAIL, folder INTEGER REFERENCES Folder (id) ON DELETE CASCADE ON UPDATE CASCADE NOT NULL, generictype INTEGER DEFAULT 0, specifictype INTEGER DEFAULT 0, filesize INTEGER DEFAULT 0)";

void EntryRecord::prepareFields(QSqlQuery &query) const
{
	query.bindValue(":FILENAME", mFileName);
	query.bindValue(":FOLDER", mFolder);
	query.bindValue(":GENERICTYPE", (int)mGenericType);
	query.bindValue(":SPECIFICTYPE", (int)mSpecificType);
	query.bindValue(":FILESIZE", mFileSize);
}

void EntryRecord::prepareInsertQuery(QSqlQuery &query) const
{
	query.prepare("INSERT INTO Entry (filename, folder, generictype, specifictype, filesize) VALUES (:FILENAME, :FOLDER, :GENERICTYPE, :SPECIFICTYPE, :FILESIZE)");
	prepareFields(query);
}

void EntryRecord::prepareUpdateQuery(QSqlQuery &query) const
{
	query.prepare("UPDATE Entry SET filename = :FILENAME, folder = :FOLDER, generictype = :GENERICTYPE, specifictype = :SPECIFICTYPE, filesize = :FILESIZE WHERE id = :ID");
	prepareFields(query);
	query.bindValue(":ID", mId);
}

void EntryRecord::prepareRemoveQuery(QSqlQuery &query) const
{
	query.prepare("DELETE FROM Entry WHERE id = :ID");
	query.bindValue(":ID", mId);
}

void EntryRecord::prepareFullSelectQueryByFolder(QSqlQuery &query, DataBase::Id folder)
{
	query.prepare("SELECT id, filename, folder, generictype, specifictype, filesize FROM Entry WHERE folder = :FOLDER");
	query.bindValue(":FOLDER", folder);
}

void EntryRecord::prepareFullSelectQuery(QSqlQuery &query)
{
	query.prepare("SELECT id, filename, folder, generictype, specifictype, filesize FROM Entry");
}

void EntryRecord::prepareSelectQuery(QSqlQuery &query) const
{
	prepareFullSelectQuery(query);
}

void EntryRecord::prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const
{
	query.prepare("SELECT id, filename, folder, generictype, specifictype, filesize FROM Entry WHERE id = :ID");
	query.bindValue(":ID", id);
}

void EntryRecord::setFromQuery(QSqlQuery &query)
{
	mId		      = query.value(0).toLongLong();
	mFileName     = query.value(1).toString();
	mFolder       = query.value(2).toLongLong();
	mGenericType  = (FileType::Generic)(query.value(3).toInt());
	mSpecificType = (FileType::Specific)(query.value(4).toInt());
	mFileSize	  = query.value(5).toLongLong();

	setIsNew(false);
	setIsChanged(false);
}

void EntryRecord::clear()
{
	mId	          = 0;
	mGenericType  = FileType::GT_UNKNOWN;
	mSpecificType = FileType::ST_UNKNOWN;
	mFolder		  = FolderRecord::TopLevel;
	mFileName.clear();

	setIsNew(true);
	setIsChanged(false);
}
