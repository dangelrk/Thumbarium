// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QColor>
#include <QCoreApplication>
#include <QHash>
#include <QList>
#include <QString>

#include "entrymodel.h"

// Coloured labels that follow from the data of a file: its type, the codec and,
// for films, the resolution. The colours belong to the program, not to the
// catalog, and are the same everywhere.
struct Tag {
	enum Group {
		Type,
		Codec,
		Resolution
	};

	Group	group = Type;
	QString text;

	bool operator==(const Tag &other) const { return (group == other.group) && (text == other.text); }
};

class Tags
{
	Q_DECLARE_TR_FUNCTIONS(Tags)

	public:
		static QList<Tag> of(const EntryModel::Item &item);
		static QList<Tag> common();		// usual ones, to choose colours for

		static QString typeName(const QString &fileName);			// "MKV"
		static QString codecName(const QString &codec);				// "hevc" -> "H.265"
		static QString resolutionName(int width, int height);		// "1080p"

		static QColor color(const Tag &tag);
		// a copy of the chosen colours, for other threads
		typedef QHash<QString, QColor> Palette;
		static Palette palette();
		static QColor  color(const Tag &tag, const Palette &palette);
		static QColor defaultColor(const Tag &tag);
		static bool	  isCustom(const Tag &tag);
		static void	  setColor(const Tag &tag, const QColor &color);	// invalid: the default again
		static QColor textColor(const QColor &background);
};
