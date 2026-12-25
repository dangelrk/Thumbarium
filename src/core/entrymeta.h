// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"
#include "entryref.h"

#include <QList>
#include <QStringList>

// Details that people enter for a file: names and values, a name may be there more
// than once (several actors). They are only in the catalog, never in the file, and
// reading a medium does not touch them.
namespace EntryMeta
{
	struct Value {
		QString name;
		QString value;

		bool operator==(const Value &other) const { return (name == other.name) && (value == other.value); }
	};
	typedef QList<Value> Values;

	// What several files have in common
	struct Field {
		QString		name;
		QStringList values;
		bool		varied = false;		// not the same in all of them, "values" is empty then
	};
	struct Edit {
		QString		name;
		QStringList values;				// instead of all others with this name, empty: none
		bool		add = false;		// besides them
	};

	const char *tableDefinition();

	// "damaged": some of them are encrypted and cannot be opened, these are left out
	bool load(DataBase *db, DataBase::Id entry, Values &values, bool *damaged = nullptr);
	bool save(DataBase *db, DataBase::Id entry, const Values &values);		// in a transaction

	QList<Field> common(const QList<Values> &files);
	Values		 edited(const Values &values, const QList<Edit> &edits);
	// In transactions of its own. Files that are not there any more are counted as skipped.
	bool		 write(DataBase *db, const QList<EntryRef> &files, const QList<Edit> &edits, int &skipped, int *damaged = nullptr);
}
