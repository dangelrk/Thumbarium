// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "thumbnailrecord.h"

#include "catalogsettings.h"
#include "videoreader.h"

#include <algorithm>

#include <QString>
#include <QVariant>
#include <QSqlQuery>

const QString ThumbnailRecord::mTableDefinition = "CREATE TABLE Preview (id INTEGER PRIMARY KEY, entry INTEGER NOT NULL REFERENCES Entry (id) ON DELETE CASCADE ON UPDATE CASCADE, kind INTEGER NOT NULL, position INTEGER NOT NULL, timems INTEGER, width INTEGER, height INTEGER, image BLOB NOT NULL, UNIQUE (entry, kind, position))";

static QByteArray context(DataBase::Id entry, MediaPreview::Kind kind, int position)
{
	return "preview/" + QByteArray::number(entry) + "/" + QByteArray::number(static_cast<int>(kind)) + "/" + QByteArray::number(position);
}

QByteArray ThumbnailRecord::stored(const DataBase *db, DataBase::Id entry, MediaPreview::Kind kind, int position, const QByteArray &jpeg)
{
	return db->cipher().seal(jpeg, context(entry, kind, position));
}

QByteArray ThumbnailRecord::jpeg(const DataBase *db, DataBase::Id entry, MediaPreview::Kind kind, int position, const QByteArray &stored)
{
	return db->cipher().open(stored, context(entry, kind, position)).value_or(QByteArray());
}

void ThumbnailRecord::prepareFields(QSqlQuery &query) const
{
	query.bindValue(":ENTRY", mEntry);
	query.bindValue(":KIND", (int)mPreview.kind);
	query.bindValue(":POSITION", mPreview.position);
	query.bindValue(":TIMEMS", mPreview.timeMs);
	query.bindValue(":WIDTH", mPreview.size.width());
	query.bindValue(":HEIGHT", mPreview.size.height());
	query.bindValue(":IMAGE", stored(mDB, mEntry, mPreview.kind, mPreview.position, mPreview.jpeg));
}

void ThumbnailRecord::prepareInsertQuery(QSqlQuery &query) const
{
	query.prepare("INSERT INTO Preview (entry, kind, position, timems, width, height, image) VALUES (:ENTRY, :KIND, :POSITION, :TIMEMS, :WIDTH, :HEIGHT, :IMAGE)");
	prepareFields(query);
}

void ThumbnailRecord::prepareUpdateQuery(QSqlQuery &query) const
{
	query.prepare("UPDATE Preview SET entry = :ENTRY, kind = :KIND, position = :POSITION, timems = :TIMEMS, width = :WIDTH, height = :HEIGHT, image = :IMAGE WHERE id = :ID");
	prepareFields(query);
	query.bindValue(":ID", mId);
}

void ThumbnailRecord::prepareRemoveQuery(QSqlQuery &query) const
{
	query.prepare("DELETE FROM Preview WHERE id = :ID");
	query.bindValue(":ID", mId);
}

void ThumbnailRecord::prepareFullSelectQueryByEntry(QSqlQuery &query, DataBase::Id entry, int count)
{
	if(count == -1) {
		query.prepare("SELECT id, entry, image, kind, position, timems, width, height FROM Preview WHERE entry = :ENTRY ORDER BY kind, position");
	} else {
		query.prepare("SELECT id, entry, image, kind, position, timems, width, height FROM Preview WHERE entry = :ENTRY ORDER BY kind, position LIMIT :COUNT");
		query.bindValue(":COUNT", count);
	}
	query.bindValue(":ENTRY", entry);
}

void ThumbnailRecord::prepareFullSelectQuery(QSqlQuery &query)
{
	query.prepare("SELECT id, entry, image, kind, position, timems, width, height FROM Preview");
}

void ThumbnailRecord::prepareSelectQuery(QSqlQuery &query) const
{
	prepareFullSelectQuery(query);
}

void ThumbnailRecord::prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const
{
	query.prepare("SELECT id, entry, image, kind, position, timems, width, height FROM Preview WHERE id = :ID");
	query.bindValue(":ID", id);
}

void ThumbnailRecord::setFromQuery(QSqlQuery &query)
{
	mId	       = query.value(0).toLongLong();
	mEntry     = query.value(1).toLongLong();
	mPreview.kind	  = (MediaPreview::Kind)query.value(3).toInt();
	mPreview.position = query.value(4).toInt();
	mPreview.timeMs	  = query.value(5).toLongLong();
	mPreview.size	  = QSize(query.value(6).toInt(), query.value(7).toInt());

	mPreview.jpeg	  = jpeg(mDB, mEntry, mPreview.kind, mPreview.position, query.value(2).toByteArray());

	setIsNew(false);
	setIsChanged(false);
}

void ThumbnailRecord::clear()
{
	mId	   = 0;
	mEntry = 0;
	mPreview = MediaPreview();

	setIsNew(true);
	setIsChanged(false);
}

bool ThumbnailRecord::loadByEntry(DataBase::Id entry)
{
	QSqlQuery query = mDB->newQuery();
	bool      res   = false;

	if(!mDB->isOpen()) return false;

	prepareFullSelectQueryByEntry(query, entry, 1);

	if(!query.exec()) return false;

	if(query.next()) {
		setFromQuery(query);
		res = true;
	}
	query.finish();

	return res;
}

int ThumbnailRecord::nearest(const QList<qint64> &times, qint64 ms)
{
	int best = -1;

	for(int i = 0; i < times.size(); i++) {
		if((best < 0) || (qAbs(times.at(i) - ms) < qAbs(times.at(best) - ms))) best = i;
	}

	return best;
}

MediaPreview ThumbnailRecord::thumbFrom(const MediaPreview &frame, qint64 ms, const MediaSettings &settings)
{
	MediaPreview thumb = MediaReader::makePreview(QImage::fromData(frame.jpeg), MediaPreview::Thumb, settings.thumbSize, settings.quality);

	thumb.timeMs = qMax<qint64>(1, ms);

	return thumb;
}

bool ThumbnailRecord::replaceFrames(DataBase *db, const EntryRef &entry, const QList<qint64> &before, const QList<qint64> &keep, const QList<MediaPreview> &added, Outcome &outcome)
{
	CatalogSettings		settings;
	QList<MediaPreview> frames;
	QList<qint64>		times;
	qint64				chosen = 0;
	bool				same   = false;
	QSqlQuery			query  = db->newQuery();

	outcome = Changed;
	if(!settings.load(db) || !entry.check(db, same)) return false;
	if(!same) return true;

	prepareFullSelectQueryByEntry(query, entry.id);
	if(!query.exec()) return false;
	while(query.next()) {
		ThumbnailRecord record(db);
		record.setFromQuery(query);
		const MediaPreview &preview = record.getPreview();
		if(preview.kind == MediaPreview::Thumb) chosen = preview.timeMs;
		if(preview.kind != MediaPreview::Frame) continue;
		times << preview.timeMs;
		if(keep.contains(preview.timeMs) && !preview.jpeg.isEmpty()) frames << preview;
	}
	if(times != before) return true;

	const qint64 title = ((chosen > 0) && !times.isEmpty()) ? times.at(nearest(times, chosen)) : -1;
	for(const MediaPreview &preview : added) {
		if(std::none_of(frames.cbegin(), frames.cend(), [&preview](const MediaPreview &frame) { return frame.timeMs == preview.timeMs; })) frames << preview;
	}
	if(frames.isEmpty()) {
		outcome = Nothing;
		return true;
	}
	std::sort(frames.begin(), frames.end(), [](const MediaPreview &a, const MediaPreview &b) { return a.timeMs < b.timeMs; });

	query.prepare("SELECT e.filename, e.generictype, d.duration FROM Entry e LEFT JOIN Detail d ON d.entry = e.id WHERE e.id = ?");
	query.addBindValue(entry.id);
	if(!query.exec() || !query.next()) return false;
	const MediaSettings values	 = settings.media(query.value(0).toString(), static_cast<FileType::Generic>(query.value(1).toInt()));
	const qint64		duration = query.value(2).toLongLong();
	query.finish();

	// Nobody knows from which picture an automatic one was made, so it is made again.
	// One that was chosen stays as long as its picture does.
	const bool stays = (title >= 0) && std::any_of(frames.cbegin(), frames.cend(), [title](const MediaPreview &frame) { return frame.timeMs == title; });
	query.prepare(stays ? "DELETE FROM Preview WHERE entry = ? AND kind = 2" : "DELETE FROM Preview WHERE entry = ? AND kind IN (0, 2)");
	query.addBindValue(entry.id);
	if(!query.exec()) return false;
	if(!stays) {
		MediaPreview thumb = thumbFrom(frames.at(VideoReader::titleFrame(frames, duration)), 0, values);
		thumb.timeMs = 0;
		frames.prepend(thumb);
	}

	int position = 0;		// it is part of the encryption
	for(MediaPreview &frame : frames) {
		if(frame.kind == MediaPreview::Frame) frame.position = position++;
		ThumbnailRecord record(db);
		record.setEntry(entry.id);
		record.setPreview(frame);
		if(!record.save()) return false;
	}

	query.prepare("UPDATE Entry SET curated = curated + 1 WHERE id = ?");
	query.addBindValue(entry.id);
	if(!query.exec()) return false;
	outcome = Replaced;
	return true;
}

bool ThumbnailRecord::chooseFrame(DataBase *db, DataBase::Id entry, qint64 ms)
{
	QSqlQuery		query = db->newQuery();
	CatalogSettings settings;		// somebody may have changed them since this connection was made

	query.prepare("SELECT filename, generictype FROM Entry WHERE id = ?");
	query.addBindValue(entry);
	if(!settings.load(db) || !query.exec() || !query.next()) return false;
	const MediaSettings values = settings.media(query.value(0).toString(), static_cast<FileType::Generic>(query.value(1).toInt()));
	query.finish();

	query.prepare("SELECT image, position FROM Preview WHERE entry = ? AND kind = 2 AND timems = ? LIMIT 1");
	query.addBindValue(entry);
	query.addBindValue(ms);
	if(!query.exec() || !query.next()) return false;

	MediaPreview frame;
	frame.jpeg = jpeg(db, entry, MediaPreview::Frame, query.value(1).toInt(), query.value(0).toByteArray());
	query.finish();
	const MediaPreview thumb = thumbFrom(frame, ms, values);
	if(thumb.jpeg.isEmpty()) return false;

	query.prepare("INSERT OR REPLACE INTO Preview (entry, kind, position, timems, width, height, image) VALUES (?, 0, 0, ?, ?, ?, ?)");
	query.addBindValue(entry);
	query.addBindValue(thumb.timeMs);
	query.addBindValue(thumb.size.width());
	query.addBindValue(thumb.size.height());
	query.addBindValue(stored(db, entry, MediaPreview::Thumb, 0, thumb.jpeg));

	return query.exec();
}
