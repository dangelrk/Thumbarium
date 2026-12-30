// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QByteArray>

class QSqlDriver;

// The driver of Qt with an SQLite that can encrypt whole files. Both are part of this
// program: what Qt or the system has may be another version on every computer.
QSqlDriver *newSqliteDriver();

// Stops the statement that is running, from any thread
void interruptSqlite(const QSqlDriver *driver);

// The first bytes of an open file, before a key was given. Not with a file handle of our
// own: on macOS and Linux closing that would take away all locks this program has on it.
QByteArray headOfSqlite(const QSqlDriver *driver, int size);
