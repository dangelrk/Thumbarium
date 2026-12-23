// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "documentreader.h"

#include <QApplication>
#include <QTest>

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

	// PDF whose pages have a red upper half; "extra" goes into each page, "trailer" into the trailer,
	// "drawing" replaces the red half
	inline QByteArray pdf(int pages, int width, int height, const QByteArray &extra = QByteArray(), const QByteArray &trailer = QByteArray(), const QByteArray &drawing = QByteArray())
	{
		const QByteArray content = !drawing.isEmpty() ? drawing : "1 0 0 rg 0 " + QByteArray::number(height / 2) + " " + QByteArray::number(width) + " " + QByteArray::number(height - height / 2) + " re f";
		QByteArrayList	 objects = {"<< /Type /Catalog /Pages 2 0 R >>", QByteArray(), "<< /Title (Ein Titel) /Author (Erika M\\374ller) >>",
									"<< /Length " + QByteArray::number(content.size()) + " >>\nstream\n" + content + "\nendstream"};
		QByteArray		 kids;
		for(int i = 0; i < pages; i++) {
			kids += QByteArray::number(objects.size() + 1) + " 0 R ";
			objects << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + QByteArray::number(width) + " " + QByteArray::number(height) + "] /Contents 4 0 R " + extra + " >>";
		}
		objects[1] = "<< /Type /Pages /Count " + QByteArray::number(pages) + " /Kids [" + kids + "] >>";

		QByteArray data = "%PDF-1.4\n", table = "0000000000 65535 f \n";
		for(qsizetype i = 0; i < objects.size(); i++) {
			table += QByteArray::number(data.size()).rightJustified(10, '0') + " 00000 n \n";
			data += QByteArray::number(i + 1) + " 0 obj\n" + objects.at(i) + "\nendobj\n";
		}
		const QByteArray count = QByteArray::number(objects.size() + 1), start = QByteArray::number(data.size());
		return data + "xref\n0 " + count + "\n" + table + "trailer\n<< /Size " + count + " /Root 1 0 R /Info 3 0 R " + trailer + " >>\nstartxref\n" + start + "\n%%EOF\n";
	}

	// TIFF structure as used by EXIF and DNG, little endian
	struct Tag {
		quint16	   id;
		quint16	   type;		// 1 byte, 2 text, 3 short, 4 long, 5 rational
		quint32	   count;
		QByteArray data;
	};

	inline QByteArray word(quint16 value)
	{
		QByteArray data(2, '\0');
		qToLittleEndian(value, data.data());
		return data;
	}

	inline Tag text(quint16 id, const QByteArray &value) { return {id, 2, static_cast<quint32>(value.size() + 1), value + '\0'}; }
	inline Tag word(quint16 id, quint16 value) { return {id, 3, 1, word(value)}; }
	inline Tag number(quint16 id, quint32 value) { return {id, 4, 1, number(value)}; }
	inline Tag degrees(quint16 id, quint32 d, quint32 m, quint32 s) { return {id, 5, 3, number(d) + number(1) + number(m) + number(1) + number(s) + number(1)}; }

	// "offset" is where the directory will be in the file; tags sorted by id
	inline QByteArray directory(quint32 offset, const QList<Tag> &tags)
	{
		QByteArray entries = word(static_cast<quint16>(tags.size())), values;
		const quint32 start = offset + 2 + 12 * tags.size() + 4;
		for(const Tag &tag : tags) {
			entries += word(tag.id) + word(tag.type) + number(tag.count);
			if(tag.data.size() <= 4) {
				entries += tag.data.leftJustified(4, '\0');
			} else {
				entries += number(start + static_cast<quint32>(values.size()));
				values += tag.data + QByteArray(tag.data.size() % 2, '\0');
			}
		}
		return entries + number(0) + values;
	}

	// Photo taken with the camera turned, somewhere in the south west
	inline QByteArray jpegWithExif(const QImage &image)
	{
		const quint32	 exifAt = 1000, gpsAt = 2000;
		QByteArray tiff = "II*" + QByteArray(1, '\0') + number(8);
		tiff += directory(8, {text(0x010f, "NIKON CORPORATION"), text(0x0110, "NIKON D70"), word(0x0112, 6), number(0x8769, exifAt), number(0x8825, gpsAt)});
		tiff = tiff.leftJustified(exifAt, '\0') + directory(exifAt, {text(0x9003, "2019:07:31 12:34:56")});
		tiff = tiff.leftJustified(gpsAt, '\0') + directory(gpsAt, {text(1, "S"), degrees(2, 33, 30, 36), text(3, "W"), degrees(4, 70, 15, 0)});

		const QByteArray jpeg	 = encoded(image, "JPG");
		const QByteArray segment = QByteArray("Exif\0\0", 6) + tiff;
		const quint16	 length	 = static_cast<quint16>(segment.size() + 2);
		return jpeg.left(2) + "\xff\xe1" + static_cast<char>(length >> 8) + static_cast<char>(length & 0xff) + segment + jpeg.mid(2);
	}

	// RAW photo without an embedded preview, turned to portrait
	inline QByteArray dng(quint16 width, quint16 height)
	{
		const quint32 pixelsAt = 1000, bytes = width * height * 2;
		QByteArray pixels;
		pixels.reserve(bytes);
		for(int y = 0; y < height; y++) {
			for(int x = 0; x < width; x++) pixels += word(static_cast<quint16>((x < width / 2) ? 40000 : 2000));
		}
		QByteArray file = "II*" + QByteArray(1, '\0') + number(8);
		file += directory(8, {number(0x00fe, 0), number(0x0100, width), number(0x0101, height), word(0x0102, 16), word(0x0103, 1), word(0x0106, 32803),
							  text(0x010f, "Test"), text(0x0110, "Camera"), number(0x0111, pixelsAt), word(0x0112, 6), word(0x0115, 1), number(0x0116, height), number(0x0117, bytes),
							  {0x828d, 3, 2, word(2) + word(2)}, {0x828e, 1, 4, QByteArray("\0\1\1\2", 4)},
							  {0xc612, 1, 4, QByteArray("\1\4\0\0", 4)}, text(0xc614, "Test Camera")});
		return file.leftJustified(pixelsAt, '\0') + pixels;
	}
}

// The tests are the program that reads PDF files, too
#define THUMBARIUM_TEST_MAIN(TestObject) \
	int main(int argc, char *argv[]) \
	{ \
		if(DocumentReader::isHelper(argc, argv)) return DocumentReader::help(); \
		QApplication app(argc, argv); \
		TestObject test; \
		QTEST_SET_MAIN_SOURCE_PATH \
		return QTest::qExec(&test, argc, argv); \
	}
