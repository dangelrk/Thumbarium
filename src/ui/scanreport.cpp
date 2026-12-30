// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "scanreport.h"

#include "appsettings.h"

static const int MostFolders = 1000;

static QString keyOf(const QString &token, const char *name)
{
	return "reports/" + token + '/' + QString::fromLatin1(name);
}

QStringList ScanReport::folders(const QString &token)
{
	return token.isEmpty() ? QStringList() : AppSettings().value(keyOf(token, "folders")).toStringList();
}

void ScanReport::setFolders(const QString &token, const QStringList &folders)
{
	if(token.isEmpty()) return;

	AppSettings settings;
	if(folders.isEmpty()) settings.remove(keyOf(token, "folders"));
	else				  settings.setValue(keyOf(token, "folders"), folders.mid(0, MostFolders));
}

bool ScanReport::isUnseen(const QString &token)
{
	return !token.isEmpty() && AppSettings().value(keyOf(token, "unseen")).toBool();
}

void ScanReport::setUnseen(const QString &token, bool unseen)
{
	if(token.isEmpty()) return;

	AppSettings settings;
	if(unseen) settings.setValue(keyOf(token, "unseen"), true);
	else	   settings.remove(keyOf(token, "unseen"));
}

QStringList ScanReport::unseen()
{
	AppSettings settings;
	QStringList result;

	settings.beginGroup("reports");
	const QStringList tokens = settings.childGroups();
	for(const QString &token : tokens) if(settings.value(token + "/unseen").toBool()) result << token;
	return result;
}

void ScanReport::forget(const QString &token)
{
	if(!token.isEmpty()) AppSettings().remove("reports/" + token);
}
