// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

// RAW photos through LibRaw
namespace RawReader
{
	// Fills in size and codec and returns the picture upright: the JPEG that the
	// camera stored in the file, or else a quick development of the RAW data
	QImage read(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop);
}
