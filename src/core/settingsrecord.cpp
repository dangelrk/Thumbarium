// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "settingsrecord.h"

#include <QVariant>
#include <QSqlQuery>

const QString SettingsRecord::mTableDefinition = "CREATE TABLE Settings (id INTEGER PRIMARY KEY, thumbsize INTEGER, previewsize INTEGER, quality INTEGER, framesize INTEGER, framespervideo INTEGER)";

void SettingsRecord::prepareFields(QSqlQuery &query) const
{
	query.bindValue(":THUMBSIZE", mThumbSize);
	query.bindValue(":PREVIEWSIZE", mPreviewSize);
	query.bindValue(":QUALITY", mQuality);
	query.bindValue(":FRAMESIZE", mFrameSize);
	query.bindValue(":FRAMESPERVIDEO", mFramesPerVideo);
}

void SettingsRecord::prepareInsertQuery(QSqlQuery &query) const
{
	query.prepare("INSERT INTO Settings (id, thumbsize, previewsize, quality, framesize, framespervideo) VALUES (1, :THUMBSIZE, :PREVIEWSIZE, :QUALITY, :FRAMESIZE, :FRAMESPERVIDEO)");
	prepareFields(query);
}

void SettingsRecord::prepareUpdateQuery(QSqlQuery &query) const
{
	query.prepare("UPDATE Settings SET thumbsize = :THUMBSIZE, previewsize = :PREVIEWSIZE, quality = :QUALITY, framesize = :FRAMESIZE, framespervideo = :FRAMESPERVIDEO WHERE id = 1");
	prepareFields(query);
}

void SettingsRecord::prepareRemoveQuery(QSqlQuery &query) const
{
	query.prepare("DELETE FROM Settings WHERE id = 1");
}

void SettingsRecord::prepareFullSelectQuery(QSqlQuery &query)
{
	query.prepare("SELECT thumbsize, previewsize, quality, framesize, framespervideo FROM Settings WHERE id = 1");
}

void SettingsRecord::prepareSelectQuery(QSqlQuery &query) const
{
	prepareFullSelectQuery(query);
}

void SettingsRecord::prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const
{
	query.prepare("SELECT thumbsize, previewsize, quality, framesize, framespervideo FROM Settings WHERE id = :ID");
	query.bindValue(":ID", id);
}

void SettingsRecord::setFromQuery(QSqlQuery &query)
{
	mThumbSize		  = query.value(0).toInt();
	mPreviewSize	  = query.value(1).toInt();
	mQuality = query.value(2).toInt();
	mFrameSize      = query.value(3).toInt();
	mFramesPerVideo	  = query.value(4).toInt();

	setIsNew(false);
	setIsChanged(false);
}

MediaSettings SettingsRecord::values() const
{
	MediaSettings values;

	values.thumbSize	  = mThumbSize;
	values.previewSize	  = mPreviewSize;
	values.frameSize	  = mFrameSize;
	values.framesPerVideo = mFramesPerVideo;
	values.quality		  = mQuality;

	return values;
}

void SettingsRecord::setValues(const MediaSettings &values)
{
	mThumbSize		= values.thumbSize;
	mPreviewSize	= values.previewSize;
	mFrameSize		= values.frameSize;
	mFramesPerVideo = values.framesPerVideo;
	mQuality		= values.quality;
	setIsChanged(true);
}
