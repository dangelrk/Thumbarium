// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QStringList>

// What went wrong while a medium was read, until somebody has seen it. The files and the
// reasons are in the catalog. The folders without access are not, and nobody may be there
// when a long job ends: both is in the program settings, by the token of the medium.
namespace ScanReport
{
	QStringList folders(const QString &token);		// without access, when it was compared last
	void		setFolders(const QString &token, const QStringList &folders);
	bool		isReadable(const QString &token);		// false: there are some, but they belong to an encrypted catalog

	bool		isUnseen(const QString &token);
	void		setUnseen(const QString &token, bool unseen);
	QStringList unseen();		// tokens, of any catalog

	void		forget(const QString &token);
}
