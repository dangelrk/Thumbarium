// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

class QIODevice;

// Reads films through the FFmpeg libraries. "device" must be open for reading
// and seekable.
namespace VideoReader
{
	// "times": see ReadOptions
	void read(QIODevice *device, MediaResult &result, const MediaSettings &settings, const StopFunction &stop, const QList<qint64> &times = {}, const std::function<void()> &progress = {}, qint64 titleMs = 0);

	// More pictures of a film, as far away from the "known" ones as possible. Each is
	// given to "found" as soon as it is there. Returns an error if there was none.
	QString readFrames(QIODevice *device, int count, QList<qint64> known, const MediaSettings &settings, const StopFunction &stop, const std::function<void(const MediaPreview &)> &found);

	// which of them makes the best thumbnail, -1 without any
	int titleFrame(const QList<MediaPreview> &frames, qint64 durationMs);

	// Music: length, tags and the picture inside
	// returns the cover, if there is one and it is wanted
	QByteArray readAudio(QIODevice *device, MediaResult &result, const StopFunction &stop, const ReadOptions &options);

	// Decodes the first picture, for image formats Qt does not know. Sets codec and size.
	QImage readImage(QIODevice *device, MediaResult &result, const StopFunction &stop, const ReadOptions &options);

	// The same for a TGA, which has nothing by which it could be recognized
	QImage readTarga(const QByteArray &data, MediaResult &result, const ReadOptions &options);
}
