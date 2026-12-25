// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "folderrecord.h"

#include <QDebug>

#include <QString>
#include <QVariant>
#include <QSqlQuery>

const QString FolderRecord::mTableDefinition = "CREATE TABLE Folder (id INTEGER PRIMARY KEY, name TEXT NOT NULL ON CONFLICT FAIL, parent INTEGER DEFAULT NULL REFERENCES Folder (id) ON DELETE CASCADE ON UPDATE CASCADE, type INTEGER DEFAULT 0, token TEXT, types TEXT, UNIQUE (parent, name))";
const DataBase::Id FolderRecord::TopLevel = 0;

void FolderRecord::prepareFields(QSqlQuery &query) const
{
	query.bindValue(":NAME", mName);
	query.bindValue(":PARENT", (mParent == TopLevel) ? QVariant(QMetaType::fromType<qlonglong>()) : mParent);
	query.bindValue(":TYPE", (int)mType);
}

void FolderRecord::prepareInsertQuery(QSqlQuery &query) const
{
	query.prepare("INSERT INTO Folder (name, parent, type) VALUES (:NAME, :PARENT, :TYPE)");
	prepareFields(query);
}

void FolderRecord::prepareUpdateQuery(QSqlQuery &query) const
{
	query.prepare("UPDATE Folder SET name = :NAME, parent = :PARENT, type = :TYPE WHERE id = :ID");
	prepareFields(query);
	query.bindValue(":ID", mId);
}

void FolderRecord::prepareRemoveQuery(QSqlQuery &query) const
{
	query.prepare("DELETE FROM Folder WHERE id = :ID");
	query.bindValue(":ID", mId);
}

void FolderRecord::prepareFullSelectQueryByNameAndParent(QSqlQuery &query, const QString &name, DataBase::Id parent)
{
	if(parent == TopLevel) {
		query.prepare("SELECT id FROM Folder WHERE parent IS NULL AND name = :NAME LIMIT 1");
	} else {
		query.prepare("SELECT id FROM Folder WHERE parent = :PARENT AND name = :NAME LIMIT 1");
		query.bindValue(":PARENT", parent);
	}
	query.bindValue(":NAME", name);
}

void FolderRecord::prepareFullSelectQueryByParent(QSqlQuery &query, DataBase::Id parent)
{
	if(parent == TopLevel) {
		query.prepare("SELECT id, name, parent, type FROM Folder WHERE parent IS NULL ORDER BY name COLLATE NOCASE ASC");
	} else {
		query.prepare("SELECT id, name, parent, type FROM Folder WHERE parent = :PARENT UNION SELECT parent, NULL, NULL, :TYPEPARENT FROM Folder WHERE id = :ID UNION SELECT NULL, NULL, NULL, :TYPEROOT ORDER BY name ASC, type ASC");
		query.bindValue(":PARENT", parent);
		query.bindValue(":ID", parent);
		query.bindValue(":TYPEPARENT", (int)FR_PARENT);
		query.bindValue(":TYPEROOT", (int)FR_ROOT);
	}
}

void FolderRecord::prepareFullSelectQuery(QSqlQuery &query)
{
	query.prepare("SELECT id, name, parent, type FROM Folder");
}

void FolderRecord::prepareSelectQuery(QSqlQuery &query) const
{
	prepareFullSelectQuery(query);
}

void FolderRecord::prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const
{
	query.prepare("SELECT id, name, parent, type FROM Folder WHERE id = :ID");
	query.bindValue(":ID", id);
}

void FolderRecord::setFromQuery(QSqlQuery &query)
{
	QVariant parent;

	mId	    = query.value(0).toLongLong();
	mName   = query.value(1).toString();
	parent  = query.value(2).toString();
	mParent = (parent.isNull()) ? TopLevel : parent.toLongLong();
	mType   = (Type)(query.value(3).toInt());

	setIsNew(false);
	setIsChanged(false);
}

void FolderRecord::clear()
{
	mId	    = 0;
	mType   = FR_UNKNOWN;
	mParent = 0;
	mName.clear();

	setIsNew(true);
	setIsChanged(false);
}

bool FolderRecord::removeEmpty(DataBase *db, DataBase::Id medium, int most, int &removed)
{
	QSqlQuery query = db->newQuery();

	query.prepare("DELETE FROM Folder WHERE id IN (WITH RECURSIVE Tree (id) AS (SELECT id FROM Folder WHERE parent = ? UNION ALL SELECT f.id FROM Folder f JOIN Tree t ON f.parent = t.id) "
				  "SELECT t.id FROM Tree t WHERE NOT EXISTS (SELECT 1 FROM Folder c WHERE c.parent = t.id) AND NOT EXISTS (SELECT 1 FROM Entry e WHERE e.folder = t.id) LIMIT ?)");
	query.addBindValue(medium);
	query.addBindValue(most);
	if(!query.exec()) return false;
	removed = query.numRowsAffected();
	return true;
}
