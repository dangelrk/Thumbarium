// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "icons.h"

#include <QFile>
#include <QGuiApplication>
#include <QPainter>
#include <QPalette>
#include <QSvgRenderer>

QPixmap Icons::pixmap(const QString &name, int size, const QColor &color, qreal ratio)
{
	QFile file(":/icons/" + name + ".svg");
	if(!file.open(QIODevice::ReadOnly)) return QPixmap();

	QByteArray svg = file.readAll();
	svg.replace("currentColor", color.name().toLatin1());

	const int pixels = qRound(size * ratio);
	QPixmap	  pixmap(pixels, pixels);
	pixmap.fill(Qt::transparent);

	QPainter	 painter(&pixmap);
	QSvgRenderer renderer(svg);
	renderer.render(&painter, QRectF(0, 0, pixels, pixels));
	painter.end();
	pixmap.setDevicePixelRatio(ratio);

	return pixmap;
}

QIcon Icons::get(const QString &name)
{
	const QPalette palette = QGuiApplication::palette();
	QIcon		   icon;

	for(int size : {16, 24, 32, 48, 64}) {
		icon.addPixmap(pixmap(name, size, palette.color(QPalette::Active, QPalette::ButtonText), 1.0));
		icon.addPixmap(pixmap(name, size, palette.color(QPalette::Disabled, QPalette::ButtonText), 1.0), QIcon::Disabled);
	}

	return icon;
}

QString Icons::forFolder(FolderRecord::Type type)
{
	switch(type) {
		case FolderRecord::FR_CD:	   return "disc";
		case FolderRecord::FR_DVD:	   return "disc-3";
		case FolderRecord::FR_BD:	   return "disc-2";
		case FolderRecord::FR_HDD:	   return "hard-drive";
		case FolderRecord::FR_NETWORK: return "network";
		case FolderRecord::FR_FLASH:   return "usb";
		case FolderRecord::FR_OTHER:   return "package";
		case FolderRecord::FR_ROOT:	   return "database";
		default:					   return "folder";
	}
}

QString Icons::forFile(FileType::Generic type)
{
	switch(type) {
		case FileType::GT_IMAGE:
		case FileType::GT_RAWIMAGE: return "image";
		case FileType::GT_VIDEO:	return "film";
		case FileType::GT_AUDIO:	return "music";
		case FileType::GT_DOCUMENT:
		case FileType::GT_COMIC:
		case FileType::GT_TEXT:
		case FileType::GT_OFFICE:	return "file-text";
		case FileType::GT_ARCHIVE:	return "package";
		case FileType::GT_FONT:		return "type";
		default:					return "file";
	}
}
