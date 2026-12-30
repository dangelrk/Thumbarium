// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QMap>
#include <QSize>
#include <QString>

#include <functional>
#include <optional>

#include "filetype.h"

class QIODevice;

// What the catalog stores of a file. Everything in src/media only ever opens
// the originals with QIODevice::ReadOnly; nothing writes next to them. Only
// OriginalJob changes originals, and only if the user has asked for exactly that.

struct MediaSettings {
	int thumbSize	   = 256;	// longest side of the overview thumbnail
	int previewSize	   = 800;	// longest side of a photo, page or cover
	int frameSize	   = 480;	// longest side of a film frame
	int framesPerVideo = 10;
	int quality		   = 50;	// JPEG
};

// The settings for a type of file, which is known only after a look at its content
typedef std::function<MediaSettings(FileType::Generic)> SettingsFunction;

struct MediaPreview {
	// stored in the catalog, never renumber
	enum Kind {
		Thumb = 0,
		Large = 1,
		Frame = 2
	};

	Kind	   kind		= Thumb;
	int		   position = 0;
	qint64	   timeMs	= 0;	// position in the film
	QSize	   size;
	QByteArray jpeg;
};

struct MediaResult {
	bool				 ok = false;
	FileType::Generic	 type = FileType::GT_UNKNOWN;	// by its content
	bool				 notMedia = false;	// the extension was misleading
	QString				 error;
	QByteArray			 fingerprint;		// see mediareader.cpp
	QList<MediaPreview>	 previews;

	int					 width	= 0;
	int					 height = 0;
	QString				 codec;

	// films
	qint64				 durationMs = 0;
	double				 frameRate	= 0.0;
	QString				 audio;				// "ac3 deu 5.1, aac eng stereo"
	QString				 subtitles;			// "deu, eng"

	// photos
	QString				 taken;				// "2019-07-31T12:00:00", camera time
	QString				 camera;
	std::optional<double> latitude;
	std::optional<double> longitude;

	// documents
	int					 pages		= 0;
	int					 pageWidth	= 0;	// first page, mm
	int					 pageHeight = 0;
	QString				 title;
	QString				 author;

	// music, texts and archives
	QString				 album;
	int					 bitRate = 0;	// kbit/s
	QString				 info;			// year and genre, first lines, content
	QByteArray			 coverKey;		// the same for the same picture

	// everything else that is in the file: names of EntryDetail::fields(), and values
	// that do not depend on the language ("1/250")
	QMap<QString, QString> extra;
	void set(const QString &field, const QString &value) { if(!value.isEmpty()) extra[field] = value.simplified().left(1000); }

	bool				 unread = false;	// the drive did not deliver everything, the file may be fine
	bool				 tooSlow = false;	// it was given up before the end, some pictures may be missing

	bool hasProblem() const { return !ok || unread || tooSlow; }		// something the user has to know
};

// returns true as soon as reading should stop (cancelled or timed out)
typedef std::function<bool()> StopFunction;

struct ReadOptions {
	// On a rotating disk only one file is read at a time. begin() waits for the
	// turn, false if it was cancelled; both may be empty.
	std::function<bool()> begin;
	std::function<void()> end;

	// Music: whether the picture with this key is needed, an album has it in every
	// file. Empty: always.
	std::function<bool(const QByteArray &key)> wantCover;

	// Before a picture is decoded that needs a lot of memory: waits until no other one
	// does, false if it was cancelled. Only asked when the turn above is given back.
	std::function<bool()> large;

	// Films: exactly these pictures, because somebody has chosen them. What is behind
	// the end is left out; if nothing remains, they are chosen as usual.
	QList<qint64> times;
	// Films: one of the pictures is from this moment, as somebody chose it for the film. 0: none
	qint64		  title = 0;

	// Films: another picture is there. For a time limit, as a slow drive needs its time for each.
	std::function<void()> progress;
};

namespace MediaReader
{
	// "type" is what the name says
	MediaResult read(const QString &fileName, FileType::Generic type, const SettingsFunction &settingsFor, const StopFunction &stop, const ReadOptions &options = ReadOptions());

	// Of the content, in both ways that are in use. For comparing with the catalog.
	QList<QByteArray> fingerprints(QIODevice *device);

	// shared by the readers
	void		 readImage(QIODevice *device, MediaResult &result, const MediaSettings &settings, const StopFunction &stop, const ReadOptions &options = ReadOptions());
	// A picture inside another file, null if it claims to be huge. With "side" it may
	// come smaller, but not smaller than that.
	QImage		 decode(const QByteArray &data, int side = 0);
	QByteArray	 toJpeg(const QImage &image, int quality);
	MediaPreview makePreview(const QImage &image, MediaPreview::Kind kind, int maxSide, int quality);
}
