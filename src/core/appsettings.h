// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QSettings>

// Program settings. If a file "portable.ini" lies next to the program (on
// macOS: next to the .app), it is used; otherwise the usual per-user folder.
class AppSettings : public QSettings
{
	public:
		AppSettings() : QSettings(fileName(), QSettings::IniFormat) {}

		static QString fileName();
		static bool isPortable();
};
