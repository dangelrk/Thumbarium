// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

class QSqlDriver;

// The driver of Qt with an SQLite that can encrypt whole files. Both are part of this
// program: what Qt or the system has may be another version on every computer.
QSqlDriver *newSqliteDriver();

// Stops the statement that is running, from any thread
void interruptSqlite(const QSqlDriver *driver);
