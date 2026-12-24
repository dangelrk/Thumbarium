// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

// Date, camera and position of a photo (EXIF) through Exiv2
namespace PhotoMetadata
{
	// Missing or damaged data is no error, the fields just stay empty
	// "data" may also be only the start of the file.
	// "thumb": the small picture that the camera stored, as it is in the file
	void read(const QByteArray &data, MediaResult &result, QByteArray *thumb = nullptr, int *orientation = nullptr);
}
