// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "catalogsettings.h"

#include "filmrecord.h"

#include <QSqlError>
#include <QVariant>

#include <algorithm>

bool CatalogSettings::Values::operator==(const Values &other) const
{
	return (thumbSize == other.thumbSize) && (previewSize == other.previewSize) && (frameSize == other.frameSize)
		   && (framesPerVideo == other.framesPerVideo) && (quality == other.quality) && (fields == other.fields);
}

int CatalogSettings::uses(FileType::Generic group)
{
	switch(group) {
		case FileType::GT_IMAGE:
		case FileType::GT_RAWIMAGE:
		case FileType::GT_DOCUMENT:
		case FileType::GT_COMIC:
		case FileType::GT_FONT:
		case FileType::GT_AUDIO:	return Thumb | Preview | Quality;		// music has covers
		case FileType::GT_VIDEO:	return Thumb | Frames | Quality;
		default:					return 0;
	}
}

int CatalogSettings::changes(const CatalogSettings &before, const QString &filename, FileType::Generic type, bool chosen) const
{
	const int			use	   = uses(type);
	const MediaSettings now	   = media(filename, type), then = before.media(filename, type);
	int					result = 0;
	const auto			look   = [&](int what, int value, int old) { if((use & what) && (value != old)) result |= (value < old) ? Smaller : Larger; };

	look(Thumb, now.thumbSize, then.thumbSize);
	look(Preview, now.previewSize, then.previewSize);
	look(Frames, now.frameSize, then.frameSize);
	if(!chosen) look(Frames, now.framesPerVideo, then.framesPerVideo);
	look(Quality, now.quality, then.quality);
	return result;
}

bool CatalogSettings::looksSame(const CatalogSettings &other, const QString &filename, FileType::Generic type) const
{
	return changes(other, filename, type) == 0;
}

QStringList CatalogSettings::tableDefinitions()
{
	return {"CREATE TABLE Settings (id INTEGER PRIMARY KEY, types TEXT NOT NULL DEFAULT '', marks INTEGER NOT NULL, markname TEXT NOT NULL)",
			"CREATE TABLE TypeSetting (name TEXT PRIMARY KEY, thumbsize INTEGER, previewsize INTEGER, framesize INTEGER, frames INTEGER, quality INTEGER, fields TEXT)"};
}

bool CatalogSettings::load(DataBase *db)
{
	QSqlQuery query = db->newQuery();

	if(!query.exec("SELECT types, marks, markname FROM Settings WHERE id = 1") || !query.next()) return false;
	CatalogSettings result;
	result.mSelection = TypeSelection::fromText(query.value(0).toString());
	result.mMarks	  = static_cast<Marks>(qBound(0, query.value(1).toInt(), 2));
	result.mMarkName  = query.value(2).toString();

	if(!query.exec("SELECT name, thumbsize, previewsize, framesize, frames, quality, fields FROM TypeSetting")) return false;
	while(query.next()) {
		const auto number = [&query](int column) { return query.isNull(column) ? std::optional<int>() : std::optional<int>(qMax(1, query.value(column).toInt())); };
		Values	   values;
		values.thumbSize	  = number(1);
		values.previewSize	  = number(2);
		values.frameSize	  = number(3);
		values.framesPerVideo = number(4);
		values.quality		  = number(5);
		if(!query.isNull(6)) values.fields = query.value(6).toString().split('\n', Qt::SkipEmptyParts);
		result.mValues.insert(query.value(0).toString(), values);
	}
	if(query.lastError().isValid()) return false;
	query.finish();
	if(!FilmRecord::loadNaming(db, result.mNaming)) return false;

	*this = result;
	return true;
}

bool CatalogSettings::save(DataBase *db) const
{
	const bool own	 = !db->transactionActive();
	QSqlQuery  query = db->newQuery();

	if(own && !db->beginTransaction()) return false;
	query.prepare("INSERT OR REPLACE INTO Settings (id, types, marks, markname) VALUES (1, ?, ?, ?)");
	query.addBindValue(mSelection.isEmpty() ? QString("") : mSelection.toText());
	query.addBindValue(static_cast<int>(mMarks));
	query.addBindValue(mMarkName);
	bool ok = query.exec() && query.exec("DELETE FROM TypeSetting");
	for(auto it = mValues.cbegin(); ok && (it != mValues.cend()); ++it) {
		const auto number = [](const std::optional<int> &value) { return value ? QVariant(*value) : QVariant(); };
		query.prepare("INSERT INTO TypeSetting (name, thumbsize, previewsize, framesize, frames, quality, fields) VALUES (?, ?, ?, ?, ?, ?, ?)");
		query.addBindValue(it.key());
		for(const auto &value : {it->thumbSize, it->previewSize, it->frameSize, it->framesPerVideo, it->quality}) query.addBindValue(number(value));
		query.addBindValue(it->fields ? QVariant(it->fields->isEmpty() ? QString("") : it->fields->join('\n')) : QVariant());
		ok = query.exec();
	}
	query.finish();
	if(!own) return ok;
	if(ok && db->commit()) return true;
	db->rollback();
	return false;
}

void CatalogSettings::fillIn()
{
	const auto set = [this](FileType::Generic group, const QStringList &fields) {
		Values values;
		values.fields = fields;
		setValues(key(group), values);
	};

	set(FileType::GT_IMAGE, {tr("People"), tr("Place"), tr("Event")});
	set(FileType::GT_RAWIMAGE, {tr("People"), tr("Place"), tr("Event")});
	set(FileType::GT_VIDEO, {tr("Actors"), tr("Director"), tr("Year of production"), tr("Genre")});
	set(FileType::GT_AUDIO, {tr("Artist"), tr("Composer"), tr("Year"), tr("Genre")});
	set(FileType::GT_DOCUMENT, {tr("Author"), tr("Subject")});
	set(FileType::GT_COMIC, {tr("Series"), tr("Author"), tr("Illustrator")});
	set(FileType::GT_OFFICE, {tr("Author"), tr("Subject")});
}

void CatalogSettings::setValues(const QString &key, const Values &values)
{
	if(values.isEmpty()) mValues.remove(key);
	else				 mValues.insert(key, values);
}

MediaSettings CatalogSettings::defaults(FileType::Generic group)
{
	MediaSettings settings;

	if((group == FileType::GT_DOCUMENT) || (group == FileType::GT_COMIC)) settings.previewSize = 1280;		// or the text could not be read
	return settings;
}

MediaSettings CatalogSettings::media(const QString &filename, FileType::Generic type) const
{
	MediaSettings result = defaults(type);
	const auto	  apply	 = [&](const Values &values) {
		if(values.thumbSize)	  result.thumbSize		= *values.thumbSize;
		if(values.previewSize)	  result.previewSize	= *values.previewSize;
		if(values.frameSize)	  result.frameSize		= *values.frameSize;
		if(values.framesPerVideo) result.framesPerVideo = *values.framesPerVideo;
		if(values.quality)		  result.quality		= *values.quality;
	};

	apply(values(key(type)));
	if(!filename.isEmpty() && (FileType::fromFileName(filename) == type)) apply(values(FileType::suffix(filename)));
	return result;
}

QStringList CatalogSettings::fields(const QString &filename, FileType::Generic type) const
{
	const Values own = (FileType::fromFileName(filename) == type) ? values(FileType::suffix(filename)) : Values();

	return own.fields ? *own.fields : values(key(type)).fields.value_or(QStringList());
}

std::optional<TypeSelection> CatalogSettings::ownSelection(DataBase *db, DataBase::Id medium)
{
	QSqlQuery query = db->newQuery();

	query.prepare("SELECT types FROM Folder WHERE id = ?");
	query.addBindValue(medium);
	if(!query.exec() || !query.next() || query.isNull(0)) return std::nullopt;
	return TypeSelection::fromText(query.value(0).toString());
}

bool CatalogSettings::setOwnSelection(DataBase *db, DataBase::Id medium, const std::optional<TypeSelection> &selection)
{
	QSqlQuery query = db->newQuery();

	query.prepare("UPDATE Folder SET types = ? WHERE id = ?");
	query.addBindValue(selection ? QVariant(selection->toText()) : QVariant());
	query.addBindValue(medium);
	return query.exec();
}

// Without the time of the last listing its names count as not complete: the window
// offers to go on, and that looks for all files again
bool CatalogSettings::selectionChanged(DataBase *db, DataBase::Id medium)
{
	QSqlQuery query = db->newQuery();

	if(medium == 0) return query.exec("UPDATE Medium SET scanned = 0 WHERE folder IN (SELECT id FROM Folder WHERE types IS NULL)");
	query.prepare("UPDATE Medium SET scanned = 0 WHERE folder = ?");
	query.addBindValue(medium);
	return query.exec();
}
