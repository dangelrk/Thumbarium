// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "entrydetail.h"

#include <QDataStream>
#include <QIODevice>
#include <QVariant>

// In an encrypted catalog the personal details are in "sealed" instead of
// their own columns
static QByteArray context(DataBase::Id entry)
{
	return "detail/" + QByteArray::number(entry);
}

const char *EntryDetail::tableDefinition()
{
	return "CREATE TABLE Detail (entry INTEGER PRIMARY KEY REFERENCES Entry (id) ON DELETE CASCADE, codec TEXT, width INTEGER, height INTEGER, "
		   "duration INTEGER, framerate REAL, audio TEXT, subtitles TEXT, taken TEXT, camera TEXT, latitude REAL, longitude REAL, "
		   "pages INTEGER, pagewidth INTEGER, pageheight INTEGER, title TEXT, author TEXT, sealed BLOB, "
		   "album TEXT, bitrate INTEGER, info TEXT, cover INTEGER, coverkey BLOB)";
}

QStringList EntryDetail::additions()
{
	return {"album TEXT", "bitrate INTEGER", "info TEXT", "cover INTEGER", "coverkey BLOB"};
}

bool EntryDetail::save(DataBase *db, DataBase::Id entry, const MediaResult &result, DataBase::Id cover)
{
	QSqlQuery query = db->newQuery();

	query.prepare("INSERT OR REPLACE INTO Detail (entry, codec, width, height, duration, framerate, audio, subtitles, taken, camera, latitude, longitude, pages, pagewidth, pageheight, title, author, sealed, album, info, bitrate, cover, coverkey) "
				  "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
	query.addBindValue(entry);
	query.addBindValue(result.codec);
	query.addBindValue(result.width);
	query.addBindValue(result.height);
	query.addBindValue(result.durationMs);
	query.addBindValue(result.frameRate);
	query.addBindValue(result.audio);
	query.addBindValue(result.subtitles);
	query.addBindValue(result.taken);
	const QList<QVariant> personal = {result.camera, result.latitude ? QVariant(*result.latitude) : QVariant(), result.longitude ? QVariant(*result.longitude) : QVariant(), result.title, result.author, result.album, result.info};
	const bool			  secret   = db->cipher().isActive();
	for(int i = 0; i < 3; i++) query.addBindValue(secret ? QVariant() : personal.at(i));
	query.addBindValue(result.pages);
	query.addBindValue(result.pageWidth);
	query.addBindValue(result.pageHeight);
	for(int i = 3; i < 5; i++) query.addBindValue(secret ? QVariant() : personal.at(i));

	QByteArray data;
	if(secret) {
		QDataStream stream(&data, QIODevice::WriteOnly);
		stream.setVersion(QDataStream::Qt_6_0);		// the same with every Qt
		stream << personal;
	}
	query.addBindValue(secret ? QVariant(db->cipher().seal(data, context(entry))) : QVariant());
	for(int i = 5; i < 7; i++) query.addBindValue(secret ? QVariant() : personal.at(i));
	query.addBindValue(result.bitRate);
	query.addBindValue((cover != 0) ? QVariant(cover) : QVariant());
	query.addBindValue(result.coverKey.isEmpty() ? QVariant() : QVariant(db->cipher().hash(result.coverKey)));

	return query.exec();
}

static QList<QVariant> unsealed(const DataBase *db, DataBase::Id entry, const QByteArray &sealed)
{
	const QByteArray data = db->cipher().open(sealed, context(entry)).value_or(QByteArray());
	QDataStream		 stream(data);
	QList<QVariant>	 personal;

	stream.setVersion(QDataStream::Qt_6_0);
	stream >> personal;
	return personal;
}

QStringList EntryDetail::names(const DataBase *db, DataBase::Id entry, const QByteArray &sealed)
{
	const QList<QVariant> personal = unsealed(db, entry, sealed);
	QStringList			  result;

	for(int i : {3, 4, 5}) if(i < personal.size()) result << personal.at(i).toString();
	return result;
}

bool EntryDetail::load(DataBase *db, DataBase::Id entry)
{
	QSqlQuery query = db->newQuery();

	*this = EntryDetail();
	query.prepare("SELECT codec, width, height, duration, framerate, audio, subtitles, taken, camera, latitude, longitude, pages, pagewidth, pageheight, title, author, sealed, album, info, bitrate, cover FROM Detail WHERE entry = ?");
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
	album	   = query.value(17).toString();
	info	   = query.value(18).toString();
	bitRate	   = query.value(19).toInt();
	cover	   = query.value(20).toLongLong();

	if(db->cipher().isActive()) {
		const QList<QVariant> personal = unsealed(db, entry, query.value(16).toByteArray());
		if(personal.size() >= 5) {
			camera = personal.at(0).toString();
			if(personal.at(1).isValid()) latitude  = personal.at(1).toDouble();
			if(personal.at(2).isValid()) longitude = personal.at(2).toDouble();
			title  = personal.at(3).toString();
			author = personal.at(4).toString();
			if(personal.size() >= 7) {
				album = personal.at(5).toString();
				info  = personal.at(6).toString();
			}
		} else {
			damaged = true;
		}
	}

	return true;
}
