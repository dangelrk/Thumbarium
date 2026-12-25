// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>

struct fz_context;
struct fz_pixmap;

// What a font looks like. Used only in the helper process of DocumentReader: fonts
// from anywhere can be damaged in every way, and they are never installed.
namespace FontSheet
{
	// WOFF is the same as TTF or OTF, only compressed. Empty if it is damaged.
	QByteArray unpacked(const QByteArray &data);

	// Family, style and the like, names as in EntryDetail::fields(); "title" and "format" as well
	QMap<QString, QString> describe(const QByteArray &data);

	// Throws errors of MuPDF. "small": only two letters, otherwise the whole sheet
	fz_pixmap *draw(fz_context *ctx, const QByteArray &data, int maxSide, bool small);
}
