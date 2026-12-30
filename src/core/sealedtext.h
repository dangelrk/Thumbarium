// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QString>

class DataBase;

// For what the program settings remember about the open catalog, such as names and paths
// of media: if the catalog is wholly encrypted, nobody shall read them there either.
// Main thread only.
namespace SealedText
{
	void use(const DataBase *db);		// the open catalog, or none

	QString seal(const QString &text);			// as it is, if the catalog is not wholly encrypted
	QString open(const QString &stored);		// empty if it belongs to another key
}
