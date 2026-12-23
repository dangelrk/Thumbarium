// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QtEndian>

// Makes small media files, so that the repository needs no samples
namespace TestFiles
{
	inline QImage picture(int width, int height, int number = 0)
	{
		QImage image(width, height, QImage::Format_RGB32);
		image.fill(QColor::fromHsv((number * 47) % 360, 200, 200));
		QPainter painter(&image);
		painter.fillRect(width / 8, height / 8, width / 3, height / 3, Qt::white);
		painter.fillRect(width / 2, height / 2, width / 4, height / 4, Qt::black);
		return image;
	}

	inline QByteArray encoded(const QImage &image, const char *format)
	{
		QByteArray data;
		QBuffer	   buffer(&data);
		image.save(&buffer, format, 85);
		return data;
	}

	inline bool write(const QString &name, const QByteArray &data)
	{
		QFile file(name);
		return file.open(QIODevice::WriteOnly) && (file.write(data) == data.size());
	}

	inline QByteArray number(quint32 value)
	{
		QByteArray data(4, '\0');
		qToLittleEndian(value, data.data());
		return data;
	}

	inline QByteArray chunk(const char *id, const QByteArray &data)
	{
		return QByteArray(id, 4) + number(static_cast<quint32>(data.size())) + data + QByteArray(data.size() % 2, '\0');
	}

	// Motion JPEG in an AVI container with index
	inline QByteArray avi(int width, int height, int frames, int framesPerSecond)
	{
		QByteArray movie = "movi", index;
		for(int i = 0; i < frames; i++) {
			const QByteArray jpeg = encoded(picture(width, height, i), "JPG");
			index += "00dc" + number(0x10) + number(static_cast<quint32>(movie.size())) + number(static_cast<quint32>(jpeg.size()));
			movie += chunk("00dc", jpeg);
		}

		const quint32 w = width, h = height, n = frames, fps = framesPerSecond;
		const QByteArray header = number(1000000 / fps) + number(0) + number(0) + number(0x10) + number(n) + number(0) + number(1) + number(0) + number(w) + number(h) + QByteArray(16, '\0');
		const QByteArray stream = "vidsMJPG" + number(0) + number(0) + number(0) + number(1) + number(fps) + number(0) + number(n) + number(0) + number(0xffffffff) + number(0) + QByteArray(8, '\0');
		const QByteArray format = number(40) + number(w) + number(h) + number(1 | (24 << 16)) + "MJPG" + number(w * h * 3) + QByteArray(16, '\0');
		const QByteArray lists	= chunk("LIST", "hdrl" + chunk("avih", header) + chunk("LIST", "strl" + chunk("strh", stream) + chunk("strf", format)));

		return chunk("RIFF", "AVI " + lists + chunk("LIST", movie) + chunk("idx1", index));
	}
}
