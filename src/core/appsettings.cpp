// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "appsettings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>

static QString portableFile()
{
	QDir dir(QCoreApplication::applicationDirPath());

#if defined(Q_OS_MACOS)
	// Thumbarium.app/Contents/MacOS
	if(dir.dirName() == "MacOS") {
		dir.cdUp();
		dir.cdUp();
		dir.cdUp();
	}
#elif defined(Q_OS_LINUX)
	// inside an AppImage the program folder is a read-only mount
	const QString appImage = qEnvironmentVariable("APPIMAGE");
	if(!appImage.isEmpty()) dir = QFileInfo(appImage).absoluteDir();
#endif

	return dir.filePath("portable.ini");
}

bool AppSettings::isPortable()
{
	return QFile::exists(portableFile());
}

QString AppSettings::fileName()
{
	if(isPortable()) return portableFile();

	return QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)).filePath("thumbarium.ini");
}
