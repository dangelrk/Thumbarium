// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

// Pictures of telescopes (FITS), as smart telescopes and programs for astronomy store them
namespace FitsReader
{
	// Recordings of sports watches are called .fit, too
	bool isFits(const QByteArray &head);

	// Fills in what the header tells and returns the picture. The values are those of the
	// sensor, nearly all of them close to black: they are stretched to show something.
	QImage read(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop);
}
