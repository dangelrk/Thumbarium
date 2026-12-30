// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "catalogsettings.h"
#include "documentreader.h"

#include <QApplication>
#include <QTest>

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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

	// On exFAT macOS removes its "._" files together with their files, Qt takes that for an error
	inline bool removeFolder(const QString &path)
	{
		return QDir(path).removeRecursively() || !QFileInfo::exists(path);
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

	// Uncompressed with a palette, as telescopes record the moon: left dark, right "colour"
	inline QByteArray paletteAvi(int width, int height, int frames, const QByteArray &colour)
	{
		QByteArray movie = "movi", index, palette;
		for(int i = 0; i < 256; i++) palette += (i == 200) ? colour + QByteArray(1, '\0') : QByteArray(4, '\0');
		const QByteArray line  = QByteArray(width / 2, '\x01') + QByteArray(width - width / 2, '\xc8') + QByteArray((4 - width % 4) % 4, '\0');
		for(int i = 0; i < frames; i++) {
			index += "00db" + number(0x10) + number(static_cast<quint32>(movie.size())) + number(static_cast<quint32>(line.size() * height));
			movie += chunk("00db", line.repeated(height));
		}

		const quint32 w = width, h = height, n = frames;
		const QByteArray header = number(100000) + number(0) + number(0) + number(0x10) + number(n) + number(0) + number(1) + number(0) + number(w) + number(h) + QByteArray(16, '\0');
		const QByteArray stream = "vidsDIB " + number(0) + number(0) + number(0) + number(1) + number(10) + number(0) + number(n) + number(0) + number(0xffffffff) + number(0) + QByteArray(8, '\0');
		const QByteArray format = number(40) + number(w) + number(h) + number(1 | (8 << 16)) + number(0) + number(static_cast<quint32>(line.size() * height)) + number(0) + number(0) + number(256) + number(0) + palette;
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

	inline Tag ratio(quint16 id, quint32 a, quint32 b) { return {id, 5, 1, number(a) + number(b)}; }

	// Photo with everything that a camera and its owner write
	inline QByteArray jpegWithMore(const QImage &image)
	{
		const quint32 exifAt = 1000;
		QByteArray tiff = "II*" + QByteArray(1, '\0') + number(8);
		tiff += directory(8, {text(0x010e, "Sonnenaufgang"), text(0x0110, "Kamera"), text(0x0131, "Programm 1.0"), text(0x013b, "J\xf6rg"), text(0x8298, "frei"), number(0x8769, exifAt)});
		tiff = tiff.leftJustified(exifAt, '\0') + directory(exifAt, {ratio(0x829a, 1, 250), ratio(0x829d, 28, 10), word(0x8827, 400), {0x9204, 10, 1, number(static_cast<quint32>(-2)) + number(3)}, word(0x9209, 1),
			ratio(0x920a, 50, 1), {0x9286, 7, 13, QByteArray("ASCII\0\0\0", 8) + "Notiz"}, word(0xa405, 75), text(0xa434, "Nikkor 50mm f/1.8")});

		const QByteArray jpeg	 = encoded(image, "JPG");
		const QByteArray segment = QByteArray("Exif\0\0", 6) + tiff;
		const quint16	 length	 = static_cast<quint16>(segment.size() + 2);
		return jpeg.left(2) + "\xff\xe1" + static_cast<char>(length >> 8) + static_cast<char>(length & 0xff) + segment + jpeg.mid(2);
	}

	inline QByteArray bigEndian(quint32 value, int bytes)
	{
		QByteArray data;
		for(int i = bytes - 1; i >= 0; i--) data += static_cast<char>((value >> (8 * i)) & 0xff);
		return data;
	}

	// Font whose signs are all triangles, "first" is the first of "count" of them
	inline QByteArray font(quint32 first = 'A', int count = 58, const QByteArray &family = "Testschrift")
	{
		const auto n16 = [](int value) { return bigEndian(static_cast<quint32>(value) & 0xffff, 2); };
		const auto n32 = [](qint64 value) { return bigEndian(static_cast<quint32>(value), 4); };
		const QByteArray glyph = n16(1) + n16(50) + n16(0) + n16(550) + n16(700) + n16(2) + n16(0) + QByteArray(3, '\1') + n16(50) + n16(250) + n16(250) + n16(0) + n16(700) + n16(-700) + QByteArray(1, '\0');		// 30 bytes
		const int glyphs = count + 1;

		QByteArray glyf, loca, hmtx;
		for(int i = 0; i < glyphs; i++) {
			loca += n32(glyf.size());
			if(i > 0) glyf += glyph;
			hmtx += n16(600) + n16(50);
		}
		loca += n32(glyf.size());

		QByteArray records, texts;
		const QList<QPair<int, QByteArray>> names = {{1, family}, {2, "Regular"}, {4, family + " Regular"}, {5, "Version 1.5"}, {9, "Erika Muster"}};
		for(const auto &name : names) {
			QByteArray wide;
			for(char c : name.second) wide += QByteArray(1, '\0') + c;
			records += n16(3) + n16(1) + n16(0x0409) + n16(name.first) + n16(static_cast<int>(wide.size())) + n16(static_cast<int>(texts.size()));
			texts += wide;
		}

		const QList<QPair<QByteArray, QByteArray>> tables = {
			{"cmap", n16(0) + n16(1) + n16(3) + n16(10) + n32(12) + n16(12) + n16(0) + n32(28) + n32(0) + n32(1) + n32(first) + n32(first + static_cast<quint32>(count) - 1) + n32(1)},
			{"glyf", glyf},
			{"head", n32(0x10000) + n32(0x10000) + n32(0) + n32(0x5f0f3cf5) + n16(0) + n16(1000) + QByteArray(16, '\0') + n16(0) + n16(0) + n16(600) + n16(700) + n16(0) + n16(8) + n16(2) + n16(1) + n16(0)},
			{"hhea", n32(0x10000) + n16(800) + n16(-200) + n16(0) + n16(600) + n16(0) + n16(0) + n16(600) + n16(1) + QByteArray(14, '\0') + n16(glyphs)},
			{"hmtx", hmtx}, {"loca", loca},
			{"maxp", n32(0x10000) + n16(glyphs) + n16(3) + n16(1) + QByteArray(22, '\0')},
			{"name", n16(0) + n16(static_cast<int>(names.size())) + n16(static_cast<int>(6 + records.size())) + records + texts}};
		QByteArray result = n32(0x10000) + n16(static_cast<int>(tables.size())) + n16(128) + n16(3) + n16(0), data;
		const qsizetype start = result.size() + 16 * tables.size();
		for(const auto &table : tables) {
			result += table.first + n32(0) + n32(start + data.size()) + n32(table.second.size());
			data += table.second + QByteArray((4 - table.second.size() % 4) % 4, '\0');
		}
		return result + data;
	}

	// The same for web pages
	inline QByteArray woff(const QByteArray &font)
	{
		const int  count = qFromBigEndian<quint16>(font.constData() + 4);
		QByteArray directory, data;
		for(int i = 0; i < count; i++) {
			const char		*entry = font.constData() + 12 + i * 16;
			const QByteArray table = font.mid(qFromBigEndian<quint32>(entry + 8), qFromBigEndian<quint32>(entry + 12));
			QByteArray		 packed = qCompress(table).mid(4);
			if(packed.size() >= table.size()) packed = table;
			directory += QByteArray(entry, 4) + bigEndian(static_cast<quint32>(44 + count * 20 + data.size()), 4) + bigEndian(static_cast<quint32>(packed.size()), 4) + bigEndian(static_cast<quint32>(table.size()), 4) + bigEndian(0, 4);
			data += packed + QByteArray((4 - packed.size() % 4) % 4, '\0');
		}
		return "wOFF" + font.left(4) + bigEndian(static_cast<quint32>(44 + directory.size() + data.size()), 4) + bigEndian(static_cast<quint32>(count), 2) + bigEndian(0, 2) + bigEndian(static_cast<quint32>(font.size()), 4) + QByteArray(24, '\0') + directory + data;
	}

	inline QByteArray iffChunk(const QByteArray &name, const QByteArray &data) { return name + bigEndian(static_cast<quint32>(data.size()), 4) + data + QByteArray(data.size() % 2, '\0'); }
	inline QByteArray form(const QByteArray &kind, const QByteArray &chunks) { return iffChunk("FORM", kind + chunks); }

	// Picture of an Amiga. "pixel" returns the number of the colour, the planes are not packed.
	inline QByteArray bitmapHeader(int width, int height, int planes, int aspectX = 10, int aspectY = 11)
	{
		return iffChunk("BMHD", bigEndian(static_cast<quint32>(width), 2) + bigEndian(static_cast<quint32>(height), 2) + QByteArray(4, '\0') + bigEndian(static_cast<quint32>(planes), 1) + QByteArray(5, '\0')
								 + bigEndian(static_cast<quint32>(aspectX), 1) + bigEndian(static_cast<quint32>(aspectY), 1) + bigEndian(static_cast<quint32>(width), 2) + bigEndian(static_cast<quint32>(height), 2));
	}
	template<typename Pixel> QByteArray planes(int width, int height, int count, bool plane, Pixel pixel)
	{
		const int  row = (width + 15) / 16 * 2;
		QByteArray data(row * height * count, '\0');
		for(int y = 0; y < height; y++) for(int x = 0; x < width; x++) for(int p = 0; p < count; p++) {
			if(!((pixel(x, y) >> p) & 1)) continue;
			const int start = plane ? (p * height + y) * row : (y * count + p) * row;
			data[start + x / 8] = static_cast<char>(data.at(start + x / 8) | (0x80 >> (x % 8)));
		}
		return data;
	}
	inline QByteArray colors(const QList<QRgb> &list)
	{
		QByteArray data;
		for(QRgb color : list) data += QByteArray(1, static_cast<char>(qRed(color))) + static_cast<char>(qGreen(color)) + static_cast<char>(qBlue(color));
		return iffChunk("CMAP", data);
	}

	// Animation: in picture n the first n columns of 8 pixels are filled with colour 1.
	// From the middle on this colour is another one.
	inline QByteArray anim(int frames, int time = 6, bool more = true)
	{
		const int		 width = 320, height = 64, columns = width / 8;
		const QByteArray head = bitmapHeader(width, height, 2);
		const auto		 timing = [time](int operation) { return iffChunk("ANHD", bigEndian(static_cast<quint32>(operation), 1) + QByteArray(13, '\0') + bigEndian(static_cast<quint32>(time), 4) + QByteArray(22, '\0')); };
		QByteArray		 result = form("ILBM", head + timing(0) + (more ? iffChunk("ANNO", "Gemacht im Test") : QByteArray()) + colors({qRgb(0, 0, 0), qRgb(255, 255, 255), qRgb(255, 0, 0), qRgb(0, 0, 255)}) + iffChunk("BODY", planes(width, height, 2, false, [](int, int) { return 0; })));
		for(int n = 1; n < frames; n++) {
			QByteArray plane;
			for(int x = 0; x < columns; x++) plane += QByteArray(1, '\1') + QByteArray(1, '\0') + static_cast<char>(height) + ((x < n * columns / frames) ? '\xff' : '\0');
			QByteArray delta = bigEndian(64, 4) + QByteArray(60, '\0') + plane;
			const QByteArray color = (more && (n == frames / 2)) ? colors({qRgb(0, 0, 0), qRgb(0, 255, 0), qRgb(255, 0, 0), qRgb(0, 0, 255)}) : QByteArray();
			result += form("ILBM", timing(5) + color + iffChunk("DLTA", delta));
		}
		return form("ANIM", result);
	}

	inline QByteArray svx(int samples, int rate, const QByteArray &texts = QByteArray(), int compression = 0)
	{
		return form("8SVX", iffChunk("VHDR", bigEndian(static_cast<quint32>(samples), 4) + QByteArray(8, '\0') + bigEndian(static_cast<quint32>(rate), 2) + bigEndian(1, 1) + bigEndian(static_cast<quint32>(compression), 1) + bigEndian(0x10000, 4)) + texts + iffChunk("BODY", QByteArray(compression ? samples / 2 + 2 : samples, '\x10')));
	}

	inline QByteArray module(const QByteArray &title, const QByteArrayList &samples, const QByteArray &mark = "M.K.")
	{
		QByteArray data = title.leftJustified(20, '\0', true);
		for(int i = 0; i < 31; i++) data += samples.value(i).leftJustified(22, '\0', true) + QByteArray(8, '\0');
		return data + '\1' + '\x7f' + QByteArray(128, '\0') + mark + QByteArray(1024, '\0');
	}

	// FLAC of 10 seconds, without the sound itself
	inline QByteArray flac(const QByteArrayList &tags, const QByteArray &cover = QByteArray())
	{
		const auto block = [](int type, bool last, const QByteArray &data) { return bigEndian((last ? 0x80 : 0) | type, 1) + bigEndian(static_cast<quint32>(data.size()), 3) + data; };
		// 44100 Hz, 2 channels, 16 bits, 441000 samples
		const QByteArray info = bigEndian(4096, 2) + bigEndian(4096, 2) + QByteArray(6, '\0') + bigEndian((44100u << 12) | (1u << 9) | (15u << 4), 4) + bigEndian(441000, 4) + QByteArray(16, 'x');
		QByteArray		 comment = number(4) + "test" + number(static_cast<quint32>(tags.size()));
		for(const QByteArray &tag : tags) comment += number(static_cast<quint32>(tag.size())) + tag;
		const QByteArray mime = "image/jpeg";
		const QByteArray picture = bigEndian(3, 4) + bigEndian(static_cast<quint32>(mime.size()), 4) + mime + bigEndian(0, 4) + QByteArray(16, '\0') + bigEndian(static_cast<quint32>(cover.size()), 4) + cover;
		return "fLaC" + block(0, false, info) + block(4, cover.isEmpty(), comment) + (cover.isEmpty() ? QByteArray() : block(6, true, picture));
	}

	// a new catalog takes nothing in
	inline bool selectTypes(DataBase &db, const TypeSelection &selection = TypeSelection::all())
	{
		db.getSettings()->setMarks(CatalogSettings::NoMarks);		// some systems tell no serial number for temporary folders
		db.getSettings()->setSelection(selection);
		return db.getSettings()->save(&db);
	}

	// ZIP file, not compressed
	inline QByteArray zip(const QList<QPair<QByteArray, QByteArray>> &files)
	{
		QByteArray data, list;
		for(const auto &file : files) {
			const QByteArray sizes = QByteArray(4, '\0') + number(static_cast<quint32>(file.second.size())) + number(static_cast<quint32>(file.second.size())) + word(static_cast<quint16>(file.first.size())) + word(0);
			list += "PK\1\2" + word(20) + word(20) + word(0) + word(0) + QByteArray(4, '\0') + sizes + QByteArray(10, '\0') + number(static_cast<quint32>(data.size())) + file.first;
			data += "PK\3\4" + word(20) + word(0) + word(0) + QByteArray(4, '\0') + sizes + file.first + file.second;
		}
		const quint16 count = static_cast<quint16>(files.size());
		return data + list + "PK\5\6" + QByteArray(4, '\0') + word(count) + word(count) + number(static_cast<quint32>(list.size())) + number(static_cast<quint32>(data.size())) + word(0);
	}

	inline quint32 crc32(const QByteArray &data)
	{
		quint32 crc = 0xffffffff;
		for(const char c : data) {
			crc ^= static_cast<uchar>(c);
			for(int i = 0; i < 8; i++) crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
		}
		return ~crc;
	}

	// The name of a file in RAR 4 (flag 0x200): something for old programs, and behind a zero Unicode
	inline QByteArray rarName(const QString &name)
	{
		QByteArray plain, data(1, '\0');
		for(qsizetype i = 0; i < name.size(); i++) {
			const ushort code = name.at(i).unicode();
			plain += (code < 0x80) ? static_cast<char>(code) : '_';
			if(i % 4 == 0) data += '\xaa';		// the next four have two bytes each
			data += word(code);
		}
		return plain + '\0' + data;
	}

	// RAR 4, not compressed. "flags" are for all files, 0x10 (solid) and 0x100 only for those
	// behind the first one.
	inline QByteArray rar4(const QList<QPair<QByteArray, QByteArray>> &files, quint16 flags = 0)
	{
		const auto block = [](const QByteArray &rest) { return word(static_cast<quint16>(crc32(rest) & 0xffff)) + rest; };
		QByteArray data	 = QByteArray("Rar!\x1a\x07\0", 7) + block(QByteArray(1, 0x73) + word((flags & 0x10) ? 8 : 0) + word(13) + QByteArray(6, '\0'));
		bool	   first = true;
		for(const auto &file : files) {
			const quint32 size = static_cast<quint32>(file.second.size());
			data += block(QByteArray(1, 0x74) + word(0x8000 | (first ? (flags & ~0x110) : flags)) + word(static_cast<quint16>(32 + file.first.size())) + number(size) + number(size) + QByteArray(1, 2)
						  + number(crc32(file.second)) + number(0x5a215000) + QByteArray(1, 20) + QByteArray(1, 0x30) + word(static_cast<quint16>(file.first.size())) + number(0x20) + file.first) + file.second;
			first = false;
		}
		return data + block(QByteArray(1, 0x7b) + word(0x4000) + word(7));
	}

	// RAR 5, not compressed
	inline QByteArray rar5(const QList<QPair<QByteArray, QByteArray>> &files)
	{
		const auto vint = [](quint64 value) {
			QByteArray data;
			for(; value > 127; value >>= 7) data += static_cast<char>(0x80 | (value & 0x7f));
			return data + static_cast<char>(value);
		};
		const auto block = [&vint](const QByteArray &rest) { const QByteArray whole = vint(static_cast<quint64>(rest.size())) + rest; return number(crc32(whole)) + whole; };
		QByteArray data	 = QByteArray("Rar!\x1a\x07\1\0", 8) + block(vint(1) + vint(0) + vint(0));
		for(const auto &file : files) {
			const quint64 size = static_cast<quint64>(file.second.size());
			data += block(vint(2) + vint(2) + vint(size) + vint(4) + vint(size) + vint(0x20) + number(crc32(file.second)) + vint(0) + vint(0) + vint(static_cast<quint64>(file.first.size())) + file.first) + file.second;
		}
		return data + block(vint(5) + vint(0) + vint(0));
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
