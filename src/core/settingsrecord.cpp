// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "settingsrecord.h"

#include <QVariant>
#include <QSqlQuery>

const QString SettingsRecord::mTableDefinition = "CREATE TABLE Settings (id INTEGER, thumbwidth INTEGER, thumbheight INTEGER, thumbcompression INTEGER, thumbaspect BOOLEAN, thumbspervideo INTEGER)";

void SettingsRecord::prepareFields(QSqlQuery &query) const
{
	query.bindValue(":WIDTH", mThumbnailWidth);
	query.bindValue(":HEIGHT", mThumbnailHeight);
	query.bindValue(":COMPRESSION", mThumbnailCompression);
	query.bindValue(":ASPECT", mThumbnailAspect);
	query.bindValue(":THUMBSPERVIDEO", mThumbnailsPerVideo);
}

void SettingsRecord::prepareInsertQuery(QSqlQuery &query) const
{
	query.prepare("INSERT INTO Settings (id, thumbwidth, thumbheight, thumbcompression, thumbaspect, thumbspervideo) VALUES (1, :WIDTH, :HEIGHT, :COMPRESSION, :ASPECT, :THUMBSPERVIDEO)");
	prepareFields(query);
}

void SettingsRecord::prepareUpdateQuery(QSqlQuery &query) const
{
	query.prepare("UPDATE Settings SET thumbwidth = :WIDTH, thumbheight = :HEIGHT, thumbcompression = :COMPRESSION, thumbaspect = :ASPECT, thumbspervideo = :THUMBSPERVIDEO WHERE id = 1");
	prepareFields(query);
}

void SettingsRecord::prepareRemoveQuery(QSqlQuery &query) const
{
	query.prepare("DELETE FROM Settings WHERE id = 1");
}

void SettingsRecord::prepareFullSelectQuery(QSqlQuery &query)
{
	query.prepare("SELECT thumbwidth, thumbheight, thumbcompression, thumbaspect, thumbspervideo FROM Settings WHERE id = 1");
}

void SettingsRecord::prepareSelectQuery(QSqlQuery &query) const
{
	prepareFullSelectQuery(query);
}

void SettingsRecord::prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const
{
	query.prepare("SELECT thumbwidth, thumbheight, thumbcompression, thumbaspect, thumbspervideo FROM Settings WHERE id = :ID");
	query.bindValue(":ID", id);
}

void SettingsRecord::setFromQuery(QSqlQuery &query)
{
	mThumbnailWidth		  = query.value(0).toInt();
	mThumbnailHeight	  = query.value(1).toInt();
	mThumbnailCompression = query.value(2).toInt();
	mThumbnailAspect      = query.value(3).toBool();
	mThumbnailsPerVideo	  = query.value(4).toInt();

	setIsNew(false);
	setIsChanged(false);
}
