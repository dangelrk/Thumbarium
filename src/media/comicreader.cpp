// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "comicreader.h"

#include "zip.h"

#include <QBuffer>
#include <QCoreApplication>

#include <archive.h>
#include <archive_entry.h>

#include <memory>

static const qint64 MostExcerpt = 1024LL * 1024 * 1024;		// only solid ones can need so much
static const int	MostFiles	= 1000000;
static const qint64 MaxHead		= 16 * 1024 * 1024;			// comments and the like

namespace {

struct Closer {
	void operator()(archive *file) const { archive_read_free(file); }
};
typedef std::unique_ptr<archive, Closer> Archive;

} // namespace

// "2.jpg" comes before "10.jpg", and what is in a folder before "folder 2/". The same
// everywhere, whatever language the system has.
static bool isBefore(const QString &a, const QString &b)
{
	const auto isDigit = [](QChar c) { return (c >= '0') && (c <= '9'); };
	const auto number  = [&isDigit](const QString &text, qsizetype &at) {
		while((at < text.size()) && (text.at(at) == '0')) at++;
		const qsizetype start = at;
		while((at < text.size()) && isDigit(text.at(at))) at++;
		return QStringView(text).mid(start, at - start);
	};

	qsizetype i = 0, k = 0;
	while((i < a.size()) && (k < b.size())) {
		if(isDigit(a.at(i)) && isDigit(b.at(k))) {
			const QStringView x = number(a, i), y = number(b, k);
			if(x.size() != y.size()) return x.size() < y.size();
			const int compared = x.compare(y);
			if(compared != 0) return compared < 0;
			continue;
		}
		const QChar x = (a.at(i) == '/') ? QChar(1) : a.at(i), y = (b.at(k) == '/') ? QChar(1) : b.at(k);
		if(x != y) return x < y;
		i++;
		k++;
	}
	return (a.size() - i) < (b.size() - k);
}

ComicReader::Pages ComicReader::pages(const QStringList &names)
{
	Pages	result;
	QString best;

	for(qsizetype i = 0; i < names.size(); i++) {
		const QString name = QString(names.at(i)).replace('\\', '/').toCaseFolded(), file = name.section('/', -1);
		// macOS puts its own files next to the pictures, with the same names
		if(file.startsWith('.') || name.startsWith("__macosx/") || name.contains("/__macosx/") || (FileType::fromFileName(file) != FileType::GT_IMAGE)) continue;
		result.count++;
		if((result.first >= 0) && !isBefore(name, best)) continue;
		result.first = i;
		best		 = name;
	}
	return result;
}

bool ComicReader::isRar(const QByteArray &head)
{
	return head.startsWith("Rar!\x1a\x07");
}

QByteArray ComicReader::readZip(QIODevice *device, MediaResult &result, const StopFunction &stop)
{
	Zip			zip(device);
	QStringList names;

	result.codec = "cbz";
	if(!zip.open(stop)) {
		if(!stop()) result.error = QCoreApplication::translate("MediaReader", "The comic is damaged or of a kind that cannot be read");
		return QByteArray();
	}
	for(const Zip::File &file : zip.files()) names << file.name;
	const Pages found = pages(names);
	result.pages = found.count;
	if(found.count == 0) {
		result.error = QCoreApplication::translate("MediaReader", "There are no pictures in the comic");
		return QByteArray();
	}

	const Zip::File &first = zip.files().at(found.first);
	if(first.locked)					result.error = QCoreApplication::translate("MediaReader", "The comic is protected with a password");
	else if(first.unpacked > MaxPage)	result.error = QCoreApplication::translate("MediaReader", "The file is too large");
	if(!result.error.isEmpty()) return QByteArray();

	const QByteArray page = zip.content(first, MaxPage);
	if(page.isEmpty()) result.error = QCoreApplication::translate("MediaReader", "The comic is damaged or of a kind that cannot be read");
	return page;
}

namespace {

// A part of a RAR file: its header, and what belongs to it
struct Block {
	enum Kind {
		Other,
		Main,
		File,
		Locked,
		End
	};
	Kind	kind   = Other;
	qint64	header = 0;			// so many bytes
	quint64 data   = 0;			// behind it
	QString name;				// of a file, empty for a folder
	bool	solid  = false;		// needs the files before it
	bool	part   = false;		// the rest is in another volume
};

// Numbers of a RAR header one after the other; once it is too short everything is 0
class Fields
{
	public:
		explicit Fields(const QByteArray &data, qsizetype at) : mData(data), mAt(at) {}

		bool	  isGood() const { return mGood; }
		qsizetype at() const { return mAt; }

		quint64 number(int bytes)
		{
			quint64 value = 0;
			if(!has(bytes)) return 0;
			for(int i = 0; i < bytes; i++) value |= static_cast<quint64>(static_cast<uchar>(mData.at(mAt++))) << (8 * i);
			return value;
		}
		// 7 bits in each byte, as in RAR 5
		quint64 variable()
		{
			quint64 value = 0;
			for(int shift = 0; shift < 64; shift += 7) {
				if(!has(1)) return 0;
				const uchar byte = static_cast<uchar>(mData.at(mAt++));
				value |= static_cast<quint64>(byte & 0x7f) << shift;
				if(!(byte & 0x80)) return value;
			}
			mGood = false;
			return 0;
		}
		QByteArray text(quint64 bytes)
		{
			if((bytes > static_cast<quint64>(mData.size())) || !has(static_cast<qsizetype>(bytes))) return QByteArray();
			const QByteArray result = mData.mid(mAt, static_cast<qsizetype>(bytes));
			mAt += result.size();
			return result;
		}

	private:
		const QByteArray &mData;
		qsizetype		  mAt;
		bool			  mGood = true;

		bool has(qsizetype bytes)
		{
			mGood = mGood && (mData.size() - mAt >= bytes);
			return mGood;
		}
};

} // namespace

// The name of a file in RAR 4: for old programs, and behind a zero the difference to Unicode
static QString rar4Name(const QByteArray &data, bool unicode)
{
	const qsizetype zero = data.indexOf('\0');
	if(!unicode) return QString::fromLatin1((zero < 0) ? data : data.left(zero));		// the order is still right
	if(zero < 0) return QString::fromUtf8(data);

	const auto byte = [&data](qsizetype at) { return (at < data.size()) ? static_cast<uchar>(data.at(at)) : uchar(0); };
	QString	   name;
	qsizetype  at	 = zero + 1;
	const int  high	 = byte(at++) << 8;
	int		   flags = 0, bits = 0;
	while((at < data.size()) && (name.size() < data.size())) {
		if(bits == 0) {
			flags = byte(at++);
			bits  = 8;
			if(at >= data.size()) break;
		}
		bits -= 2;
		switch((flags >> bits) & 3) {
			case 0: name += QChar(byte(at++)); break;
			case 1: name += QChar(high | byte(at++)); break;
			case 2:
				name += QChar(byte(at) | (byte(at + 1) << 8));
				at += 2;
				break;
			case 3: {		// the same as in the old name
				const int length = byte(at++);
				const int more	 = (length & 0x80) ? byte(at++) : 0;
				for(int i = 0; (i < (length & 0x7f) + 2) && (name.size() < data.size()); i++) {
					const int old = (name.size() < zero) ? byte(name.size()) : 0;
					name += QChar((length & 0x80) ? (high | ((old + more) & 0xff)) : old);
				}
				break;
			}
		}
	}
	return name;
}

static bool readRar4(QIODevice *device, Block &block)
{
	QByteArray header = device->read(7);
	Fields	   start(header, 2);
	const int  type = static_cast<int>(start.number(1)), flags = static_cast<int>(start.number(2)), size = static_cast<int>(start.number(2));

	if(!start.isGood() || (size < 7)) return false;
	header += device->read(size - 7);
	if(header.size() != size) return false;
	block.header = size;

	Fields fields(header, 7);
	switch(type) {
		case 0x73:
			block.kind = (flags & 0x80) ? Block::Locked : Block::Main;
			return true;
		case 0x7b:
			block.kind = Block::End;
			return true;
		case 0x74:
		case 0x7a: {
			block.data = fields.number(4);
			fields.text(4 + 1 + 4 + 4 + 1 + 1);		// size, system, checksum, time, version, method
			const quint64 length = fields.number(2);
			fields.number(4);
			if(flags & 0x100) {
				block.data |= fields.number(4) << 32;
				fields.number(4);
			}
			const QByteArray name = fields.text(length);
			if(!fields.isGood()) return false;
			if(type == 0x7a) return true;
			block.kind	= Block::File;
			block.solid = flags & 0x10;
			block.part	= flags & 0x03;
			if((flags & 0xe0) != 0xe0) block.name = rar4Name(name, flags & 0x200);
			return true;
		}
		default:
			if(flags & 0x8000) block.data = fields.number(4);
			return fields.isGood();
	}
}

static bool readRar5(QIODevice *device, Block &block)
{
	QByteArray	  header = device->peek(4 + 10);
	Fields		  start(header, 4);
	const quint64 size = start.variable();

	if(!start.isGood() || (size == 0) || (size > 2 * 1024 * 1024)) return false;
	block.header = start.at() + static_cast<qint64>(size);
	header		 = device->read(block.header);
	if(header.size() != block.header) return false;

	Fields		  fields(header, start.at());
	const quint64 type = fields.variable(), flags = fields.variable();
	if(flags & 1) fields.variable();		// more behind the name
	if(flags & 2) block.data = fields.variable();
	if(type == 1) block.kind = Block::Main;
	if(type == 4) block.kind = Block::Locked;
	if(type == 5) block.kind = Block::End;
	if(type != 2) return fields.isGood();

	const quint64 kind = fields.variable();
	fields.variable();						// size
	fields.variable();						// attributes
	if(kind & 2) fields.number(4);			// time
	if(kind & 4) fields.number(4);			// checksum
	block.kind	= Block::File;
	block.solid = fields.variable() & 0x40;
	block.part	= flags & 0x18;
	fields.variable();						// system
	const QByteArray name = fields.text(fields.variable());
	if(!(kind & 1)) block.name = QString::fromUtf8(name);
	return fields.isGood();
}

ComicReader::Excerpt ComicReader::excerptRar(QIODevice *device, const StopFunction &stop, const std::function<bool()> &large)
{
	struct Place {
		qint64 group = 0;		// where the files begin that it needs
		qint64 end	 = 0;
		bool   part	 = false;
	};
	Excerpt			 result;
	QStringList		 names;
	QList<Place>	 places;
	qint64			 group = 0, files = 0;		// the first file
	const qint64	 size  = device->size();

	if(!device->seek(0)) return result;
	const bool isNew = (device->peek(8) == QByteArray("Rar!\x1a\x07\1\0", 8));
	for(qint64 at = isNew ? 8 : 7; !stop();) {
		if(at == size) {		// old ones may have no end
			result.complete = true;
			break;
		}
		Block block;
		if(!device->seek(at) || !(isNew ? readRar5(device, block) : readRar4(device, block))) break;
		if(block.kind == Block::Locked) {
			result.locked = true;
			return result;
		}
		if(block.kind == Block::End) {
			result.complete = true;
			break;
		}
		const quint64 left = static_cast<quint64>(size - at - block.header);
		if((block.header > size - at) || (block.data > left)) break;
		const qint64 end = at + block.header + static_cast<qint64>(block.data);
		if(block.kind == Block::File) {
			if(files == 0) files = at;
			// a folder in between has no data, the files behind it still need those before it
			if((!block.solid && !block.name.isEmpty()) || (group == 0)) group = at;
			if(names.size() >= MostFiles) break;		// nobody has that many pages
			names << block.name;
			places << Place{group, end, block.part};
		}
		at = end;
	}

	const Pages found = pages(names);
	result.pages = found.count;
	if((found.count == 0) || stop()) return result;

	const Place &place = places.at(found.first);
	if(place.part) {
		result.complete = false;
		return result;
	}
	if(place.end - place.group > MostExcerpt) {
		result.tooLarge = true;
		return result;
	}
	if((place.end - place.group > Large) && large && !large()) return result;
	// what stands in front of the files belongs to all of them
	if((files > MaxHead) || !device->seek(0)) return result;
	QByteArray data = device->read(files);
	if((data.size() != files) || !device->seek(place.group)) return result;
	const qint64 whole = files + place.end - place.group;
	data.reserve(whole);
	while((data.size() < whole) && !stop()) {
		const QByteArray part = device->read(qMin<qint64>(1024 * 1024, whole - data.size()));
		if(part.isEmpty()) return result;
		data += part;
	}
	if(data.size() != whole) return result;
	// libarchive wants to see a few bytes behind a packed file, or it leaves out the last
	// piece of it without a word: the usual end of an archive
	if(isNew) data += QByteArray::fromHex("1d77565103050400");
	result.data = data;
	return result;
}

static Archive opened(const QByteArray &data)
{
	Archive file(archive_read_new());

	if(!file) return file;
	archive_read_support_format_rar(file.get());
	archive_read_support_format_rar5(file.get());
	if(archive_read_open_memory(file.get(), data.constData(), static_cast<size_t>(data.size())) != ARCHIVE_OK) file.reset();
	return file;
}

static QString nameOf(archive_entry *entry)
{
	if(const char *name = archive_entry_pathname_utf8(entry)) return QString::fromUtf8(name);
	if(const wchar_t *name = archive_entry_pathname_w(entry)) return QString::fromWCharArray(name);
	return QString::fromLatin1(archive_entry_pathname(entry));		// the order is still right
}

// The names in a RAR 4 file: libarchive stops at the second file of a "solid" one, which
// needs all files before it. Its first one it can unpack, and that is nearly always page 1.
static QStringList solidNames(const QByteArray &data)
{
	QStringList names;
	const auto	word  = [&data](qsizetype at) { return static_cast<uchar>(data.at(at)) | (static_cast<uchar>(data.at(at + 1)) << 8); };
	const auto	dword = [&word](qsizetype at) { return static_cast<quint32>(word(at)) | (static_cast<quint32>(word(at + 2)) << 16); };

	for(qsizetype at = 7; at + 7 <= data.size();) {
		const int	  type = static_cast<uchar>(data.at(at + 2)), flags = word(at + 3), size = word(at + 5);
		const quint64 left = static_cast<quint64>(data.size() - at);
		quint64		  whole = size;
		if((size < 7) || (static_cast<quint64>(size) > left) || (type == 0x7b)) break;		// the end
		if((type == 0x74) || (type == 0x7a)) {
			if(size < 32) break;
			whole += dword(at + 7);
			const int more = (flags & 0x100) ? 8 : 0, length = word(at + 26);
			if(size < 32 + more + length) break;
			if(more && (dword(at + 32) != 0)) break;		// 4 GB and more, that much is not here
			if(type == 0x74) {
				// behind a zero the same once more in Unicode
				QByteArray name = data.mid(at + 32 + more, length);
				if(name.contains('\0')) name.truncate(name.indexOf('\0'));
				names << (((flags & 0xe0) == 0xe0) ? QString() : QString::fromLatin1(name));		// a folder
			}
		} else if(flags & 0x8000) {
			if(size < 11) break;
			whole += dword(at + 7);
		}
		if(whole > left) break;
		at += static_cast<qsizetype>(whole);
	}
	return names;
}

ComicReader::Unpacked ComicReader::unpackRar(const QByteArray &data)
{
	Unpacked	   result;
	QStringList	   names;
	archive_entry *entry  = nullptr;
	int			   status = ARCHIVE_FATAL;

	Archive file = opened(data);
	if(!file) {
		result.error = "not a RAR file";
		return result;
	}
	while(((status = archive_read_next_header(file.get(), &entry)) == ARCHIVE_OK) || (status == ARCHIVE_WARN)) names << ((archive_entry_filetype(entry) == AE_IFREG) ? nameOf(entry) : QString());
	if(status != ARCHIVE_EOF) {
		result.error = archive_error_string(file.get());
		if(result.error.isEmpty()) result.error = "damaged";
		if(result.error.contains("solid")) {
			names = solidNames(data);
			if(!names.isEmpty()) status = ARCHIVE_EOF;
		}
	}
	result.locked	  = (status != ARCHIVE_EOF) && (archive_read_has_encrypted_entries(file.get()) > 0);
	const Pages found = pages(names);
	if(status == ARCHIVE_EOF) result.pages = found.count;		// nobody knows how many a damaged one has
	if(result.locked) return result;
	if(found.count == 0) {
		if(status == ARCHIVE_EOF) result.error.clear();
		return result;
	}

	file = opened(data);
	for(qsizetype i = 0; file && (i <= found.first); i++) {
		status = archive_read_next_header(file.get(), &entry);
		if((status == ARCHIVE_OK) || (status == ARCHIVE_WARN)) continue;
		result.error = archive_error_string(file.get());
		return result;
	}
	if(!file) return result;
	if(archive_entry_is_encrypted(entry)) {
		result.locked = true;
		return result;
	}
	if(archive_entry_size_is_set(entry) && (static_cast<quint64>(qMax<qint64>(0, archive_entry_size(entry))) > MaxPage)) {
		result.error = "too large";
		return result;
	}

	// what is there of a damaged picture may be enough
	QByteArray part(1024 * 1024, Qt::Uninitialized);
	la_ssize_t count = 0;
	while((count = archive_read_data(file.get(), part.data(), static_cast<size_t>(part.size()))) > 0) {
		if(static_cast<quint64>(result.first.size() + count) > MaxPage) {
			result.first.clear();
			result.error = "too large";
			return result;
		}
		result.first.append(part.constData(), count);
	}
	if(!result.first.isEmpty()) result.error.clear();
	else if(count < 0)			result.error = archive_error_string(file.get());
	else						result.error = "empty page";
	return result;
}

void ComicReader::show(QByteArray &page, MediaResult &result, const MediaSettings &settings, const StopFunction &stop, const ReadOptions &options)
{
	MediaResult picture;
	QBuffer		buffer(&page);

	buffer.open(QIODevice::ReadOnly);
	MediaReader::readImage(&buffer, picture, settings, stop, options);
	result.previews = picture.previews;
	result.error	= picture.error;
	result.ok		= picture.ok;
}
