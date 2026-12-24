// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

class QIODevice;

// Files without a picture: what they are about, read from as few bytes as possible
namespace OfficeReader
{
	void readText(QIODevice *device, const QString &ending, MediaResult &result);
	void readOffice(QIODevice *device, const QString &ending, MediaResult &result, const StopFunction &stop);
	void readArchive(QIODevice *device, const QString &ending, MediaResult &result, const StopFunction &stop);
}
