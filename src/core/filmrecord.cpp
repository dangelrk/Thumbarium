// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "filmrecord.h"

#include "filetype.h"

#include <QSqlQuery>
#include <QVariant>

#include <algorithm>

// To be raised whenever FilmTitle finds something else in a name: then all are made anew
static const int Rules = 3;

const char *const FilmRecord::Columns = "f.marks, f.key, f.year, f.part, f.lines, f.codec, f.audio";

static const char *Fields = "key TEXT NOT NULL, year INTEGER NOT NULL, part INTEGER NOT NULL, marks INTEGER NOT NULL, lines INTEGER NOT NULL, codec TEXT, audio TEXT, rules INTEGER NOT NULL)";

QStringList FilmRecord::tableDefinitions()
{
	// another program may have been faster
	return {QString("CREATE TABLE IF NOT EXISTS Film (entry INTEGER PRIMARY KEY REFERENCES Entry (id) ON DELETE CASCADE, ") + Fields,
			"CREATE INDEX IF NOT EXISTS FilmKey ON Film (key)",
			QString("CREATE INDEX IF NOT EXISTS FilmContent ON Entry (filesize, fingerprint) WHERE generictype = %1").arg(FileType::GT_VIDEO),
			"CREATE TRIGGER IF NOT EXISTS FilmRenamed AFTER UPDATE OF filename ON Entry WHEN old.filename <> new.filename BEGIN DELETE FROM Film WHERE entry = new.id; END"};
}

bool FilmRecord::addTable(DataBase *db)
{
	QSqlQuery query = db->newQuery();

	if(db->beginTransaction()) {
		const QStringList all  = tableDefinitions();
		const bool		  made = std::all_of(all.cbegin(), all.cend(), [&query](const QString &sql) { return query.exec(sql); });
		query.finish();
		if(made && db->commit()) return true;
		db->rollback();
	}
	return query.exec(QString("CREATE TEMP TABLE Film (entry INTEGER PRIMARY KEY, ") + Fields);
}

static bool prepareStore(QSqlQuery &query)
{
	return query.prepare("INSERT OR REPLACE INTO Film (entry, key, year, part, marks, lines, codec, audio, rules) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)");
}

static bool storeOne(QSqlQuery &query, DataBase::Id entry, const QString &fileName)
{
	const FilmTitle title = FilmTitle::of(fileName);
	const auto		text  = [](const QString &value) { return value.isEmpty() ? QVariant() : QVariant(value); };

	query.bindValue(0, entry);
	query.bindValue(1, title.key.isNull() ? QString("") : title.key);
	query.bindValue(2, title.year);
	query.bindValue(3, title.part);
	query.bindValue(4, title.marks);
	query.bindValue(5, title.lines);
	query.bindValue(6, text(title.codec));
	query.bindValue(7, text(title.audio));
	query.bindValue(8, Rules);
	return query.exec();
}

bool FilmRecord::store(DataBase *db, DataBase::Id entry, const QString &fileName)
{
	QSqlQuery query = db->newQuery();

	return prepareStore(query) && storeOne(query, entry, fileName);
}

bool FilmRecord::fill(DataBase *db, const std::function<bool()> &stop)
{
	const int page = 2000;		// others want to write as well
	QSqlQuery query = db->newQuery();

	// New files have the highest numbers, so the last one tells. A gap in between, from an
	// older program that has renamed a file, waits until there is something to do.
	if(!query.exec("SELECT rules FROM Film ORDER BY entry LIMIT 1")) return false;
	const int rules = query.next() ? query.value(0).toInt() : Rules;
	query.finish();
	if(rules != Rules) {
		if(!db->beginTransaction()) return false;
		if(!query.exec("DELETE FROM Film") || !db->commit()) {
			db->rollback();
			return false;
		}
	}
	const QString films = QString("generictype = %1").arg(FileType::GT_VIDEO);
	if(!query.exec("SELECT max(id) FROM Entry WHERE " + films) || !query.next()) return false;
	const DataBase::Id highest = query.value(0).toLongLong();
	query.finish();
	if(!query.exec(QString("SELECT 1 FROM Film WHERE entry = %1").arg(highest))) return false;
	if((highest == 0) || query.next()) return true;
	query.finish();

	QSqlQuery write = db->newQuery();
	query.setForwardOnly(true);
	query.prepare("SELECT e.id, e.filename FROM Entry e LEFT JOIN Film f ON f.entry = e.id WHERE e.id > ? AND e." + films + " AND f.entry IS NULL ORDER BY e.id LIMIT ?");
	for(DataBase::Id last = 0;;) {
		if(stop() || !db->beginTransaction()) return false;
		int	 count = 0;
		bool ok	   = prepareStore(write);
		query.bindValue(0, last);
		query.bindValue(1, page);
		ok = ok && query.exec();
		while(ok && query.next()) {
			last = query.value(0).toLongLong();
			ok	 = storeOne(write, last, query.value(1).toString());
			count++;
		}
		query.finish();
		write.finish();
		if(!ok || !db->commit()) {
			db->rollback();
			return false;
		}
		if(count < page) return true;
	}
}

FilmTitle FilmRecord::read(const QSqlQuery &query, int column, const QString &fileName)
{
	if(query.isNull(column)) return FilmTitle::of(fileName);

	FilmTitle title;
	title.marks = query.value(column).toInt();
	title.key	= query.value(column + 1).toString();
	title.year	= query.value(column + 2).toInt();
	title.part	= query.value(column + 3).toInt();
	title.lines = query.value(column + 4).toInt();
	title.codec = query.value(column + 5).toString();
	title.audio = query.value(column + 6).toString();
	return title;
}
