// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QColor>
#include <QCoreApplication>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include "entrymodel.h"

// Coloured labels that follow from the data of a file: its type, the codec and,
// for films, the resolution and the sound. The colours belong to the program, not to the
// catalog, and are the same everywhere.
struct Tag {
	enum Group {
		Type,
		Codec,
		Resolution,
		Audio,
		Version			// of a film, as its name says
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
		static QList<Tag> versions(const EntryModel::Item &item);
		static QList<Tag> common();		// usual ones, to choose colours for

		static QString typeName(const QString &fileName);			// "MKV"
		static QString codecName(const QString &codec);				// "hevc" -> "H.265"
		static QString resolutionName(int width, int height);		// "1080p"
		static QString audioName(const QString &codec);				// "eac3" -> "E-AC3"

		// A film may have several audio tracks: that in this language gets the tag, or
		// else the first one. For the whole program, may be asked for in any thread.
		struct Language {
			QString		code;		// "de"
			QString		name;		// as its speakers write it
			QStringList tags;		// what films call it
		};
		static const QList<Language> &languages();
		static QString audioLanguage();							// empty: always the first track
		static void	   setAudioLanguage(const QString &code);
		// "ac3 eng 5.1, dts deu 5.1" -> "dts", see MediaResult::audio
		static QString audioCodec(const QString &tracks, const QString &language);
		// The better this track sounds the more: first the codec, then the channels. 0: none
		// True only if all tracks say their language, and none is this one
		static bool isForeign(const QString &tracks, const QString &language);
		static int audioRank(const QString &tracks, const QString &language);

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
