// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

class QIODevice;

// Reads films through the FFmpeg libraries. "device" must be open for reading
// and seekable.
namespace VideoReader
{
	void read(QIODevice *device, MediaResult &result, const MediaSettings &settings, const StopFunction &stop);

	// Music: length, tags and the picture inside
	// returns the cover, if there is one and it is wanted
	QByteArray readAudio(QIODevice *device, MediaResult &result, const StopFunction &stop, const ReadOptions &options);

	// Decodes the first picture, for image formats Qt does not know. Sets codec and size.
	QImage readImage(QIODevice *device, MediaResult &result, const StopFunction &stop);
}
