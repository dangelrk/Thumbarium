// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "zip.h"

#include "officereader.h"

#include <QIODevice>

#include <zlib.h>

static const quint64 MaxDirectory = 32 * 1024 * 1024;

QByteArray Zip::readAt(quint64 offset, quint64 size)
{
	if((offset > static_cast<quint64>(mDevice->size())) || !mDevice->seek(static_cast<qint64>(offset))) return QByteArray();
	return mDevice->read(static_cast<qint64>(qMin<quint64>(size, mDevice->size() - offset)));
}

namespace {

// 0 beyond the end
quint64 number(const QByteArray &data, qsizetype at, int bytes)
{
	quint64 result = 0;

	if((at < 0) || (at + bytes > data.size())) return 0;
	for(int i = bytes - 1; i >= 0; i--) result = (result << 8) | static_cast<uchar>(data.at(at + i));
	return result;
}
quint16 word(const QByteArray &data, qsizetype at) { return static_cast<quint16>(number(data, at, 2)); }
quint32 dword(const QByteArray &data, qsizetype at) { return static_cast<quint32>(number(data, at, 4)); }
quint64 qword(const QByteArray &data, qsizetype at) { return number(data, at, 8); }

} // namespace

bool Zip::open(const StopFunction &stop)
{
	const quint64	 size  = mDevice->size();
	const quint64	 start = size - qMin<quint64>(size, 65536 + 22);
	const QByteArray end   = readAt(start, 65536 + 22);
	const QByteArray mark("PK\5\6", 4);

	// the comment behind it may contain the same characters
	const qsizetype last = end.lastIndexOf(mark);
	qsizetype		at	 = last;
	while((at >= 0) && (at + 22 + word(end, at + 20) != end.size())) at = (at == 0) ? -1 : end.lastIndexOf(mark, at - 1);
	if(at < 0) at = last;
	if(at < 0) return false;

	quint64 count = word(end, at + 10), length = dword(end, at + 12), offset = dword(end, at + 16), behind = start + at;
	if((length == 0xffffffff) || (offset == 0xffffffff)) {		// more than 4 GB
		if((at < 20) || (dword(end, at - 20) != 0x07064b50)) return false;
		QByteArray large = readAt(qword(end, at - 12), 56);
		behind			 = (behind >= 76) ? behind - 76 : 0;
		if(dword(large, 0) != 0x06064b50) large = readAt(behind, 56);
		if(dword(large, 0) != 0x06064b50) return false;
		count  = qword(large, 32);
		length = qword(large, 40);
		offset = qword(large, 48);
	}
	if(length > MaxDirectory) return false;

	QByteArray data = readAt(offset, length);
	if((count > 0) && (dword(data, 0) != 0x02014b50) && (length <= behind)) {
		// something was put in front of the archive, a program that unpacks it for example
		data   = readAt(behind - length, length);
		mShift = behind - length - offset;
	}
	if((count > 0) && (dword(data, 0) != 0x02014b50)) return false;
	for(qsizetype i = 0; (i + 46 <= data.size()) && (dword(data, i) == 0x02014b50) && !stop();) {
		File file;
		file.locked	  = (word(data, i + 8) & 1) != 0;
		file.method	  = word(data, i + 10);
		file.packed	  = dword(data, i + 20);
		file.unpacked = dword(data, i + 24);
		file.offset	  = dword(data, i + 42);
		const int name = word(data, i + 28), extra = word(data, i + 30), comment = word(data, i + 32);
		const QByteArray raw = data.mid(i + 46, name);
		file.name = OfficeReader::decoded(raw, true);

		// the real sizes of large files are in an extra field, in this order
		for(qsizetype k = i + 46 + name; k + 4 <= i + 46 + name + extra;) {
			const int id = word(data, k), part = word(data, k + 2);
			if(id == 1) {
				qsizetype value = k + 4;
				for(quint64 *field : {&file.unpacked, &file.packed, &file.offset}) {
					if(*field != 0xffffffff) continue;
					*field = qword(data, value);
					value += 8;
				}
			}
			k += 4 + part;
		}
		if(!file.name.endsWith('/')) mFiles << file;
		i += 46 + name + extra + comment;
	}

	return true;
}

QByteArray Zip::content(const QString &name)
{
	for(const File &file : std::as_const(mFiles)) if(file.name == name) return content(file);
	return QByteArray();
}

QByteArray Zip::content(const File &file, quint64 limit)
{
	const quint64	 offset = file.offset + mShift;
	const QByteArray header = readAt(offset, 30);
	if(dword(header, 0) != 0x04034b50) return QByteArray();
	const QByteArray packed = readAt(offset + 30 + word(header, 26) + word(header, 28), qMin(file.packed, limit));
	if(file.method == 0) return packed;
	if(file.method != 8) return QByteArray();

	// it may claim to be large, but nothing gets more than 1032 times as large
	QByteArray result(static_cast<qsizetype>(qMin(qMin(file.unpacked, limit), static_cast<quint64>(packed.size()) * 1032)), '\0');
	z_stream   stream = {};
	if(inflateInit2(&stream, -MAX_WBITS) != Z_OK) return QByteArray();
	stream.next_in	 = reinterpret_cast<Bytef *>(const_cast<char *>(packed.constData()));
	stream.avail_in	 = static_cast<uInt>(packed.size());
	stream.next_out	 = reinterpret_cast<Bytef *>(result.data());
	stream.avail_out = static_cast<uInt>(result.size());
	inflate(&stream, Z_FINISH);
	result.truncate(static_cast<qsizetype>(stream.total_out));
	inflateEnd(&stream);
	return result;
}
