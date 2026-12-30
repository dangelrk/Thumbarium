// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "sqlitedriver.h"

#include "qsql_sqlite_p.h"

#include <sqlite3.h>

#include <QVariant>

QSqlDriver *newSqliteDriver()
{
	return new QSQLiteDriver;
}

void interruptSqlite(const QSqlDriver *driver)
{
	const QVariant handle = driver->handle();
	sqlite3		  *db	  = (handle.isValid() && (qstrcmp(handle.typeName(), "sqlite3*") == 0)) ? *static_cast<sqlite3 *const *>(handle.constData()) : nullptr;

	if(db != nullptr) sqlite3_interrupt(db);
}
