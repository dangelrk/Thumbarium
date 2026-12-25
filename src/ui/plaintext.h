// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QString>

// Message boxes and labels take a text with tags for HTML. A name must not become a
// link or a picture by that, so it gets angle quotes that look much the same.
inline QString plain(QString text)
{
	return text.replace('<', QChar(0x2039)).replace('>', QChar(0x203a));
}
