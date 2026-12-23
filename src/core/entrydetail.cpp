// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "entrydetail.h"

#include <QVariant>

const char *EntryDetail::tableDefinition()
{
	return "CREATE TABLE Detail (entry INTEGER PRIMARY KEY REFERENCES Entry (id) ON DELETE CASCADE, codec TEXT, width INTEGER, height INTEGER, "
		   "duration INTEGER, framerate REAL, audio TEXT, subtitles TEXT, taken TEXT, camera TEXT, latitude REAL, longitude REAL, "
		   "pages INTEGER, pagewidth INTEGER, pageheight INTEGER, title TEXT, author TEXT)";
}

bool EntryDetail::save(DataBase *db, DataBase::Id entry, const MediaResult &result)
{
	QSqlQuery query = db->newQuery();

	query.prepare("INSERT OR REPLACE INTO Detail (entry, codec, width, height, duration, framerate, audio, subtitles, taken, camera, latitude, longitude, pages, pagewidth, pageheight, title, author) "
				  "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
	query.addBindValue(entry);
	query.addBindValue(result.codec);
	query.addBindValue(result.width);
	query.addBindValue(result.height);
	query.addBindValue(result.durationMs);
	query.addBindValue(result.frameRate);
	query.addBindValue(result.audio);
	query.addBindValue(result.subtitles);
	query.addBindValue(result.taken);
	query.addBindValue(result.camera);
	query.addBindValue(result.latitude ? QVariant(*result.latitude) : QVariant());
	query.addBindValue(result.longitude ? QVariant(*result.longitude) : QVariant());
	query.addBindValue(result.pages);
	query.addBindValue(result.pageWidth);
	query.addBindValue(result.pageHeight);
	query.addBindValue(result.title);
	query.addBindValue(result.author);

	return query.exec();
}

bool EntryDetail::load(DataBase *db, DataBase::Id entry)
{
	QSqlQuery query = db->newQuery();

	*this = EntryDetail();
	query.prepare("SELECT codec, width, height, duration, framerate, audio, subtitles, taken, camera, latitude, longitude, pages, pagewidth, pageheight, title, author FROM Detail WHERE entry = ?");
	query.addBindValue(entry);
	if(!query.exec() || !query.next()) return false;

	codec	   = query.value(0).toString();
	width	   = query.value(1).toInt();
	height	   = query.value(2).toInt();
	durationMs = query.value(3).toLongLong();
	frameRate  = query.value(4).toDouble();
	audio	   = query.value(5).toString();
	subtitles  = query.value(6).toString();
	taken	   = query.value(7).toString();
	camera	   = query.value(8).toString();
	if(!query.isNull(9))  latitude	= query.value(9).toDouble();
	if(!query.isNull(10)) longitude = query.value(10).toDouble();
	pages	   = query.value(11).toInt();
	pageWidth  = query.value(12).toInt();
	pageHeight = query.value(13).toInt();
	title	   = query.value(14).toString();
	author	   = query.value(15).toString();

	return true;
}
