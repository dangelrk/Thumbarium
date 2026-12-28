// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QSettings>

// Program settings. If a file "portable.ini" or "portable.txt" lies next to the program
// (on macOS: next to the .app), they are in "portable.ini" there; otherwise in the usual
// per-user folder. The package only has the second one, so an update keeps the settings.
class AppSettings : public QSettings
{
	public:
		AppSettings() : QSettings(fileName(), QSettings::IniFormat) {}

		static QString fileName();
		static bool isPortable();
};
