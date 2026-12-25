// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"
#include "entrymeta.h"
#include "mediareader.h"

#include <QCoreApplication>
#include <QMap>

// Technical data of a photo, film or document, one row per entry
struct EntryDetail {
	Q_DECLARE_TR_FUNCTIONS(EntryDetail)

	public:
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
	int		pages	   = 0;
	int		pageWidth  = 0;		// mm
	int		pageHeight = 0;
	QString title;
	QString author;		// or artist
	QString album;
	int		bitRate = 0;	// kbit/s
	QString info;			// year and genre, first lines of a text, content of an archive
	QMap<QString, QString> extra;	// see fields()
	DataBase::Id cover = 0;	// the file whose picture this one has as well, often itself
	bool	damaged	   = false;		// the encrypted part cannot be opened

	// What can be read from files besides the size and the like, in the order in which
	// it is shown. The names never change, fieldTitle() is for people.
	static const QStringList &fields();
	static QString fieldTitle(const QString &field);
	static QString text(const QString &field, const QString &value);		// "1/250 s"
	static bool	   isSearched(const QString &field);						// numbers would be found everywhere

	// The details people enter can replace what was read: they are stored as
	// "#lens", so that they still fit in another language and after reading again
	static QString replacing(const QString &field) { return '#' + field; }
	static QString shownName(const QString &name);							// of such a detail, or any other
	EntryMeta::Values values(bool music) const;								// everything that can be replaced
	static QStringList unpack(const QString &packed);						// for searching

	// title, author, album and the rest out of the encrypted part
	static QStringList names(const DataBase *db, DataBase::Id entry, const QByteArray &sealed);

	static const char *tableDefinition();

	static bool save(DataBase *db, DataBase::Id entry, const MediaResult &result, DataBase::Id cover = 0);
	bool		load(DataBase *db, DataBase::Id entry);
};
