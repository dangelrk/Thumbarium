// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"
#include "mediareader.h"

// Technical data of a photo or film, one row per entry
struct EntryDetail {
	int		width	   = 0;
	int		height	   = 0;
	QString codec;
	qint64	durationMs = 0;
	double	frameRate  = 0.0;
	QString audio;
	QString subtitles;
	QString taken;
	QString camera;
	std::optional<double> latitude;
	std::optional<double> longitude;

	static const char *tableDefinition();

	static bool save(DataBase *db, DataBase::Id entry, const MediaResult &result);
	bool		load(DataBase *db, DataBase::Id entry);
};
