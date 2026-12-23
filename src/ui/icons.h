// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QIcon>

#include "filetype.h"
#include "folderrecord.h"

// The icons are drawn in the text colour, so they fit light and dark themes
namespace Icons
{
	QIcon	get(const QString &name);
	QPixmap pixmap(const QString &name, int size, const QColor &color, qreal ratio);

	QString forFolder(FolderRecord::Type type);
	QString forFile(FileType::Generic type);
}
