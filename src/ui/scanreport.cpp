// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "scanreport.h"

#include "appsettings.h"
#include "sealedtext.h"

#include <QJsonArray>
#include <QJsonDocument>

static const int MostFolders = 1000;

static QString keyOf(const QString &token, const char *name)
{
	return "reports/" + token + '/' + QString::fromLatin1(name);
}

QStringList ScanReport::folders(const QString &token)
{
	QStringList result;

	if(token.isEmpty()) return result;
	const QVariant		stored = AppSettings().value(keyOf(token, "folders"));
	const QJsonDocument read   = QJsonDocument::fromJson(SealedText::open(stored.toString()).toUtf8());
	if(!read.isArray()) return isReadable(token) ? stored.toStringList() : result;		// as it was stored at first
	const QJsonArray list = read.array();
	for(const QJsonValue &folder : list) result << folder.toString();
	return result;
}

void ScanReport::setFolders(const QString &token, const QStringList &folders)
{
	if(token.isEmpty()) return;

	AppSettings settings;
	QStringList first = folders.mid(0, MostFolders);
	if(folders.size() > MostFolders) first << QString("... (+%1)").arg(folders.size() - MostFolders);
	if(folders.isEmpty()) settings.remove(keyOf(token, "folders"));
	else				  settings.setValue(keyOf(token, "folders"), SealedText::seal(QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(first)).toJson(QJsonDocument::Compact))));
}

bool ScanReport::isReadable(const QString &token)
{
	const QString stored = AppSettings().value(keyOf(token, "folders")).toString();

	return stored.isEmpty() || !SealedText::open(stored).isEmpty();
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
