// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "entryrecord.h"

#include <QString>
#include <QVariant>
#include <QSqlQuery>

const QString EntryRecord::mTableDefinition = "CREATE TABLE Entry (id INTEGER PRIMARY KEY, filename TEXT NOT NULL, folder INTEGER NOT NULL REFERENCES Folder (id) ON DELETE CASCADE ON UPDATE CASCADE, generictype INTEGER NOT NULL DEFAULT 0, filesize INTEGER NOT NULL DEFAULT 0, mtime INTEGER, fingerprint BLOB, status INTEGER NOT NULL DEFAULT 0, error TEXT, curated INTEGER NOT NULL DEFAULT 0, UNIQUE (folder, filename))";

void EntryRecord::prepareFields(QSqlQuery &query) const
{
	query.bindValue(":FILENAME", mFileName);
	query.bindValue(":FOLDER", mFolder);
	query.bindValue(":GENERICTYPE", (int)mGenericType);
	query.bindValue(":MTIME", mModified);
	query.bindValue(":STATUS", (int)mStatus);
	query.bindValue(":ERROR", mError);
	query.bindValue(":FILESIZE", mFileSize);
}

void EntryRecord::prepareInsertQuery(QSqlQuery &query) const
{
	query.prepare("INSERT INTO Entry (filename, folder, generictype, filesize, mtime, status, error) VALUES (:FILENAME, :FOLDER, :GENERICTYPE, :FILESIZE, :MTIME, :STATUS, :ERROR)");
	prepareFields(query);
}

void EntryRecord::prepareUpdateQuery(QSqlQuery &query) const
{
	query.prepare("UPDATE Entry SET filename = :FILENAME, folder = :FOLDER, generictype = :GENERICTYPE, filesize = :FILESIZE, mtime = :MTIME, status = :STATUS, error = :ERROR WHERE id = :ID");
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
	query.prepare("SELECT id, filename, folder, generictype, filesize, mtime, status, error FROM Entry WHERE folder = :FOLDER ORDER BY filename COLLATE NOCASE");
	query.bindValue(":FOLDER", folder);
}

void EntryRecord::prepareFullSelectQuery(QSqlQuery &query)
{
	query.prepare("SELECT id, filename, folder, generictype, filesize, mtime, status, error FROM Entry");
}

void EntryRecord::prepareSelectQuery(QSqlQuery &query) const
{
	prepareFullSelectQuery(query);
}

void EntryRecord::prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const
{
	query.prepare("SELECT id, filename, folder, generictype, filesize, mtime, status, error FROM Entry WHERE id = :ID");
	query.bindValue(":ID", id);
}

void EntryRecord::setFromQuery(QSqlQuery &query)
{
	mId		      = query.value(0).toLongLong();
	mFileName     = query.value(1).toString();
	mFolder       = query.value(2).toLongLong();
	mGenericType  = (FileType::Generic)(query.value(3).toInt());
	mFileSize	  = query.value(4).toLongLong();
	mModified	  = query.value(5).toLongLong();
	mStatus		  = (Status)(query.value(6).toInt());
	mError		  = query.value(7).toString();

	setIsNew(false);
	setIsChanged(false);
}

void EntryRecord::clear()
{
	mId	          = 0;
	mGenericType  = FileType::GT_UNKNOWN;
	mFileSize	  = 0;
	mModified	  = 0;
	mStatus		  = ES_OK;
	mError.clear();
	mFolder		  = FolderRecord::TopLevel;
	mFileName.clear();

	setIsNew(true);
	setIsChanged(false);
}
