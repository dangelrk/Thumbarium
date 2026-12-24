// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

// RAW photos through LibRaw
namespace RawReader
{
	// Fills in size and codec and returns the picture upright: the JPEG that the
	// camera stored in the file, or else a quick development of the RAW data
	// Only the picture that the camera stored, without reading the rest of the
	// file. Null if there is none that is large enough.
	QImage readEmbedded(const QString &fileName, MediaResult &result, const MediaSettings &settings, const StopFunction &stop);

	QImage read(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop);
}
