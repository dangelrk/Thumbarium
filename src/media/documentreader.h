// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

// PDF files through MuPDF
namespace DocumentReader
{
	// Fills in number and size of the pages, title and author and returns the
	// first page as a picture, its longest side as long as the settings say
	QImage read(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop);
}
