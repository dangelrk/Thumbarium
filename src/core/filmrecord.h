// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"
#include "entryref.h"
#include "filmtitle.h"

#include <QStringList>

#include <functional>
#include <utility>

// What the name of a film says, kept in the catalog: to find it out again and again
// would take too long. The table came later than the others. Older programs can use the
// catalog nevertheless, SQLite itself takes away what no longer fits to a name. So a film
// may have no record, then its name has to be asked.
namespace FilmRecord
{
	QStringList tableDefinitions();
	bool		hasTables(DataBase *db);
	// For a catalog without them. If it cannot be written, there is an empty table for this connection.
	bool addTables(DataBase *db);

	// in the transaction that writes the name
	bool store(DataBase *db, DataBase::Id entry, const QString &fileName);

	// All films without a record. Fast if there are none; stopped or failed it goes on the next time.
	bool fill(DataBase *db, const std::function<bool()> &stop = [] { return false; });

	// Somebody has looked at these: they are not the same film, whatever they are called
	typedef std::pair<DataBase::Id, DataBase::Id> Pair;
	bool setApart(DataBase *db, const QList<std::pair<EntryRef, EntryRef>> &films, bool apart);		// those that are not the same files any more are left out
	bool loadApart(DataBase *db, QList<Pair> &films);

	// How films are named from now on: all records are made anew. Not for a catalog that cannot be written.
	bool setNaming(DataBase *db, const FilmNaming &naming);
	bool loadNaming(DataBase *db, FilmNaming &naming);

	// columns of the table "f" for read()
	extern const char *const Columns;
	const int				 ColumnCount = 7;
	FilmTitle read(const QSqlQuery &query, int column, const QString &fileName, const FilmNaming &naming);		// without "title"
}
