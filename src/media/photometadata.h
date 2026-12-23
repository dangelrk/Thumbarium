// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

// Date, camera and position of a photo (EXIF) through Exiv2
namespace PhotoMetadata
{
	// Missing or damaged data is no error, the fields just stay empty
	void read(const QByteArray &data, MediaResult &result);
}
