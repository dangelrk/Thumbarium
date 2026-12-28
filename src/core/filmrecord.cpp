// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "filmrecord.h"

#include "catalogsettings.h"
#include "filetype.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <algorithm>

// To be raised whenever FilmTitle finds something else in a name: then all are made anew
static const int Rules = 6;

const char *const FilmRecord::Columns = "f.marks, f.key, f.year, f.part, f.lines, f.codec, f.audio";

static const char *ApartFields = "other INTEGER NOT NULL%1, PRIMARY KEY (one, other)) WITHOUT ROWID";		// "one" is the smaller number
static const char *Fields = "key TEXT NOT NULL, year INTEGER NOT NULL, part INTEGER NOT NULL, marks INTEGER NOT NULL, lines INTEGER NOT NULL, codec TEXT, audio TEXT, rules INTEGER NOT NULL)";

QStringList FilmRecord::tableDefinitions()
{
	// another program may have been faster
	return {QString("CREATE TABLE IF NOT EXISTS Film (entry INTEGER PRIMARY KEY REFERENCES Entry (id) ON DELETE CASCADE, ") + Fields,
			"CREATE INDEX IF NOT EXISTS FilmKey ON Film (key)",
			QString("CREATE INDEX IF NOT EXISTS FilmContent ON Entry (filesize, fingerprint) WHERE generictype = %1").arg(FileType::GT_VIDEO),
			QString("CREATE INDEX IF NOT EXISTS PhotoContent ON Entry (filesize, fingerprint, generictype) WHERE generictype IN (%1, %2)").arg(FileType::GT_IMAGE).arg(FileType::GT_RAWIMAGE),
			QString("CREATE INDEX IF NOT EXISTS MusicFolder ON Entry (folder) WHERE generictype = %1").arg(FileType::GT_AUDIO),
			"CREATE TRIGGER IF NOT EXISTS FilmRenamed AFTER UPDATE OF filename ON Entry WHEN old.filename <> new.filename BEGIN DELETE FROM Film WHERE entry = new.id; END",
			"CREATE TABLE IF NOT EXISTS FilmApart (one INTEGER NOT NULL REFERENCES Entry (id) ON DELETE CASCADE, " + QString(ApartFields).arg(" REFERENCES Entry (id) ON DELETE CASCADE"),
			"CREATE TABLE IF NOT EXISTS FilmNaming (id INTEGER PRIMARY KEY, patterns TEXT NOT NULL, words TEXT NOT NULL)",
			"CREATE INDEX IF NOT EXISTS FilmApartOther ON FilmApart (other)"};		// or removing a file would look at all of them
}

bool FilmRecord::hasTables(DataBase *db)
{
	QSqlQuery query = db->newQuery();

	return query.exec("SELECT count(*) FROM sqlite_master WHERE name IN ('Film', 'FilmApart', 'PhotoContent', 'MusicFolder', 'FilmNaming')") && query.next() && (query.value(0).toInt() == 5);
}

bool FilmRecord::addTables(DataBase *db)
{
	QSqlQuery query = db->newQuery();

	// Somebody else may be writing for long. Nobody waits for that: it works without, and the
	// next time there is another chance.
	const int  patience = db->patience();
	db->setPatience(200);
	query.exec("PRAGMA busy_timeout = 200");
	const bool begun = db->beginTransaction();
	db->setPatience(patience);
	query.exec(QString("PRAGMA busy_timeout = %1").arg(patience));
	query.finish();
	if(begun) {
		const QStringList all  = tableDefinitions();
		const bool		  made = std::all_of(all.cbegin(), all.cend(), [&query](const QString &sql) { return query.exec(sql); });
		query.finish();
		if(made && db->commit()) return true;
		db->rollback();
	}
	// only what is missing: a temporary one would hide what is in the catalog
	const auto missing = [&query](const char *name) { return query.exec(QString("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = '%1'").arg(QString::fromLatin1(name))) && query.next() && (query.value(0).toInt() == 0); };
	if(missing("Film") && !query.exec(QString("CREATE TEMP TABLE Film (entry INTEGER PRIMARY KEY, ") + Fields)) return false;
	return !missing("FilmApart") || query.exec("CREATE TEMP TABLE FilmApart (one INTEGER NOT NULL, " + QString(ApartFields).arg(QString()));
}

// Only as long as this connection is open, for a catalog that cannot be written
static bool isTemporary(DataBase *db, const char *table = "Film")
{
	QSqlQuery query = db->newQuery();

	return query.exec(QString("SELECT 1 FROM sqlite_temp_master WHERE type = 'table' AND name = '%1'").arg(QString::fromLatin1(table))) && query.next();
}

bool FilmRecord::setApart(DataBase *db, const QList<std::pair<EntryRef, EntryRef>> &films, bool apart)
{
	const qsizetype portion = 500;		// a scan may be waiting

	if(isTemporary(db, "FilmApart")) return false;		// it would be forgotten

	for(qsizetype i = 0; i < films.size(); i += portion) {
		if(!db->beginTransaction()) return false;
		QSqlQuery query = db->newQuery();
		bool	  ok	= query.prepare(apart ? "INSERT OR IGNORE INTO FilmApart (one, other) VALUES (?, ?)" : "DELETE FROM FilmApart WHERE one = ? AND other = ?");
		for(qsizetype k = i; ok && (k < qMin(films.size(), i + portion)); k++) {
			const auto &[a, b] = films.at(k);
			bool first = false, second = false;
			ok = a.check(db, first) && b.check(db, second);
			if(!ok || !first || !second || (a.id == b.id)) continue;
			query.bindValue(0, qMin(a.id, b.id));
			query.bindValue(1, qMax(a.id, b.id));
			ok = query.exec();
		}
		query.finish();
		if(!ok || !db->commit()) {
			db->rollback();
			return false;
		}
	}
	return true;
}

bool FilmRecord::loadApart(DataBase *db, QList<Pair> &films)
{
	QSqlQuery query = db->newQuery();

	films.clear();
	query.setForwardOnly(true);
	if(!query.exec("SELECT one, other FROM FilmApart")) return false;
	while(query.next()) films << Pair(query.value(0).toLongLong(), query.value(1).toLongLong());
	return !query.lastError().isValid();
}

// How the names of this catalog are read, in one number
static int rulesOf(DataBase *db)
{
	return Rules + 1000 * db->getSettings()->naming().number();
}

bool FilmRecord::loadNaming(DataBase *db, FilmNaming &naming)
{
	QSqlQuery query = db->newQuery();

	naming = FilmNaming();
	// a catalog of an older version has no such table yet, but one that is busy is another matter
	if(!query.exec("SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'FilmNaming'")) return false;
	if(!query.next()) return true;
	query.finish();
	if(!query.exec("SELECT patterns, words FROM FilmNaming WHERE id = 1")) return false;
	if(query.next()) naming = FilmNaming(query.value(0).toString().split('\n'), query.value(1).toString().split('\n'));
	return true;
}

bool FilmRecord::setNaming(DataBase *db, const FilmNaming &naming)
{
	if(isTemporary(db)) return false;
	if(!hasTables(db)) addTables(db);		// somebody was writing when this was opened
	if(!db->beginTransaction()) return false;
	QSqlQuery query = db->newQuery();
	query.prepare("INSERT OR REPLACE INTO FilmNaming (id, patterns, words) VALUES (1, ?, ?)");
	// joined, an empty list is a null string, and that would be NULL
	for(const QStringList &lines : {naming.patterns(), naming.words()}) query.addBindValue(lines.isEmpty() ? QString("") : lines.join('\n'));
	const bool ok = query.exec();
	query.finish();
	if(!ok || !db->commit()) {
		db->rollback();
		return false;
	}
	db->getSettings()->setNaming(naming);
	return fill(db);
}

static bool prepareStore(QSqlQuery &query)
{
	return query.prepare("INSERT OR REPLACE INTO Film (entry, key, year, part, marks, lines, codec, audio, rules) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)");
}

static bool storeOne(QSqlQuery &query, DataBase::Id entry, const QString &fileName, const FilmNaming &naming, int rules)
{
	const FilmTitle title = FilmTitle::of(fileName, naming);
	const auto		text  = [](const QString &value) { return value.isEmpty() ? QVariant() : QVariant(value); };

	query.bindValue(0, entry);
	query.bindValue(1, title.key.isNull() ? QString("") : title.key);
	query.bindValue(2, title.year);
	query.bindValue(3, title.part);
	query.bindValue(4, title.marks);
	query.bindValue(5, title.lines);
	query.bindValue(6, text(title.codec));
	query.bindValue(7, text(title.audio));
	query.bindValue(8, rules);
	return query.exec();
}

bool FilmRecord::store(DataBase *db, DataBase::Id entry, const QString &fileName)
{
	QSqlQuery query = db->newQuery();

	return prepareStore(query) && storeOne(query, entry, fileName, db->getSettings()->naming(), rulesOf(db));
}

bool FilmRecord::fill(DataBase *db, const std::function<bool()> &stop)
{
	const int page = 2000;		// others want to write as well
	QSqlQuery query = db->newQuery();

	if(isTemporary(db)) return true;		// nobody would see it
	// another connection may have changed it since this one was opened
	FilmNaming naming;
	if(!loadNaming(db, naming)) return false;
	db->getSettings()->setNaming(naming);
	const int own = rulesOf(db);
	if(!query.exec(QString("SELECT 1 FROM Film WHERE rules <> %1 LIMIT 1").arg(own))) return false;
	const bool old = query.next();
	query.finish();
	if(old) {
		if(!db->beginTransaction()) return false;
		if(!query.exec(QString("DELETE FROM Film WHERE rules <> %1").arg(own)) || !db->commit()) {
			db->rollback();
			return false;
		}
	}
	const QString films = QString("generictype = %1").arg(FileType::GT_VIDEO);
	// also a gap in between, from an older program that has renamed a file
	if(!query.exec("SELECT 1 FROM Entry WHERE " + films + " AND NOT EXISTS (SELECT 1 FROM Film WHERE entry = Entry.id) LIMIT 1")) return false;
	if(!query.next()) return true;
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
			ok	 = storeOne(write, last, query.value(1).toString(), naming, own);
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

FilmTitle FilmRecord::read(const QSqlQuery &query, int column, const QString &fileName, const FilmNaming &naming)
{
	if(query.isNull(column)) return FilmTitle::of(fileName, naming);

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
