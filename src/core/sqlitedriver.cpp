// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "sqlitedriver.h"

#include "qsql_sqlite_p.h"

QSqlDriver *newSqliteDriver()
{
	return new QSQLiteDriver;
}
