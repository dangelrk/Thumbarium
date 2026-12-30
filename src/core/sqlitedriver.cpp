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

static sqlite3 *handleOf(const QSqlDriver *driver)
{
	const QVariant handle = driver->handle();

	return (handle.isValid() && (qstrcmp(handle.typeName(), "sqlite3*") == 0)) ? *static_cast<sqlite3 *const *>(handle.constData()) : nullptr;
}

void interruptSqlite(const QSqlDriver *driver)
{
	sqlite3 *db = handleOf(driver);

	if(db != nullptr) sqlite3_interrupt(db);
}

QByteArray headOfSqlite(const QSqlDriver *driver, int size)
{
	sqlite3		 *db   = handleOf(driver);
	sqlite3_file *file = nullptr;
	QByteArray	  head(size, Qt::Uninitialized);

	if((db == nullptr) || (sqlite3_file_control(db, "main", SQLITE_FCNTL_FILE_POINTER, &file) != SQLITE_OK) || (file == nullptr) || (file->pMethods == nullptr)) return QByteArray();
	return (file->pMethods->xRead(file, head.data(), size, 0) == SQLITE_OK) ? head : QByteArray();
}
