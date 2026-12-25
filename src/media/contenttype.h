// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

class QIODevice;

// What a file really is. On an Amiga the name says little: often there is no suffix
// at all, and ".iff" can be a picture, an animation or a sound.
namespace ContentType
{
	static const int HeadSize = 2048;		// enough to tell

	// whether the content decides and not the suffix
	bool isDoubtful(const QString &suffix);

	// GT_UNKNOWN: nothing that can be shown
	FileType::Generic of(const QByteArray &head, const QString &suffix);

	bool isModule(const QByteArray &head);

	// Tracker modules: title, names of the samples (there is often a message in them)
	void readModule(QIODevice *device, MediaResult &result);
}
