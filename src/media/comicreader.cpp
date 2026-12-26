// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "comicreader.h"

#include "zip.h"

#include <QBuffer>
#include <QCoreApplication>

#include <archive.h>
#include <archive_entry.h>

#include <memory>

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
