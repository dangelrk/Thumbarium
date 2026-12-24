// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "officereader.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QIODevice>
#include <QStringDecoder>
#include <QXmlStreamReader>

#include <zlib.h>

static const int	MaxInfo		 = 1000;				// characters
static const int	TextStart	 = 4096;				// bytes
static const int	MaxNames	 = 40;					// of the content of an archive
static const qint64 MaxDirectory = 32 * 1024 * 1024;	// of an archive
static const qint64 MaxUnpacked	 = 256 * 1024;			// title and author are at the start
static const int	MaxHeaders	 = 600;					// of a TAR file, each may be a way for the head

namespace {
struct Text {
	Q_DECLARE_TR_FUNCTIONS(OfficeReader)
};
}

// What 128 to 255 mean in DOS (names in ZIP files, .nfo), and 128 to 159 in Windows
static const char16_t DosCharacters[] =
	u"\u00c7\u00fc\u00e9\u00e2\u00e4\u00e0\u00e5\u00e7\u00ea\u00eb\u00e8\u00ef\u00ee\u00ec\u00c4\u00c5"
	u"\u00c9\u00e6\u00c6\u00f4\u00f6\u00f2\u00fb\u00f9\u00ff\u00d6\u00dc\u00a2\u00a3\u00a5\u20a7\u0192"
	u"\u00e1\u00ed\u00f3\u00fa\u00f1\u00d1\u00aa\u00ba\u00bf\u2310\u00ac\u00bd\u00bc\u00a1\u00ab\u00bb"
	u"\u2591\u2592\u2593\u2502\u2524\u2561\u2562\u2556\u2555\u2563\u2551\u2557\u255d\u255c\u255b\u2510"
	u"\u2514\u2534\u252c\u251c\u2500\u253c\u255e\u255f\u255a\u2554\u2569\u2566\u2560\u2550\u256c\u2567"
	u"\u2568\u2564\u2565\u2559\u2558\u2552\u2553\u256b\u256a\u2518\u250c\u2588\u2584\u258c\u2590\u2580"
	u"\u03b1\u00df\u0393\u03c0\u03a3\u03c3\u00b5\u03c4\u03a6\u0398\u03a9\u03b4\u221e\u03c6\u03b5\u2229"
	u"\u2261\u00b1\u2265\u2264\u2320\u2321\u00f7\u2248\u00b0\u2219\u00b7\u221a\u207f\u00b2\u25a0\u00a0";
static const char16_t WindowsCharacters[] =
	u"\u20ac\ufffd\u201a\u0192\u201e\u2026\u2020\u2021\u02c6\u2030\u0160\u2039\u0152\ufffd\u017d\ufffd"
	u"\ufffd\u2018\u2019\u201c\u201d\u2022\u2013\u2014\u02dc\u2122\u0161\u203a\u0153\ufffd\u017e\u0178";

static QString decoded(const QByteArray &data, bool dos = false)
{
	const auto encoding = QStringConverter::encodingForData(data);
	if(encoding) return QStringDecoder(*encoding).decode(data);

	// the end may lie in the middle of a character
	for(int cut = 0; cut < ((data.size() >= TextStart) ? 4 : 1); cut++) {
		QStringDecoder decoder(QStringConverter::Utf8, QStringConverter::Flag::Stateless);
		const QString  text = decoder.decode(QByteArrayView(data).chopped(cut));
		if(!decoder.hasError()) return text;
	}

	QString result = QString::fromLatin1(data);
	for(QChar &c : result) {
		if(c.unicode() < 128) continue;
		if(dos)						c = DosCharacters[c.unicode() - 128];
		else if(c.unicode() < 160) c = WindowsCharacters[c.unicode() - 128];
	}
	return result;
}

// .nfo files come from DOS or from Windows. The lines and blocks of the one are
// capital letters and rare characters in the other.
static bool isDos(const QByteArray &data)
{
	int dos = 0, windows = 0;

	for(const char c : data) {
		const uchar value = static_cast<uchar>(c);
		if((value < 0x80) || (value == 0xdf)) continue;		// 0xdf is a sharp s or a block
		if((value < 0xa0) || ((value >= 0xb0) && (value < 0xe0))) dos++;
		else windows++;
	}
	return dos > windows;
}

static QString cleaned(const QString &text)
{
	QString result;

	const QList<uint> characters = text.toUcs4();		// an emoji is two QChar
	for(const uint c : characters) {
		if(result.size() >= MaxInfo) break;
		if(c == '\t') result += ' ';
		else if((c == '\n') || QChar::isPrint(c)) result += QChar::fromUcs4(c);
	}
	return result.trimmed();
}

void OfficeReader::readText(QIODevice *device, const QString &ending, MediaResult &result)
{
	const bool		 list = (ending == "m3u") || (ending == "m3u8") || (ending == "pls") || (ending == "cue");
	const QByteArray data = device->read(list ? 1024 * 1024 : TextStart);
	const QString	 text = decoded(data, (ending == "nfo") && isDos(data)).replace("\r\n", "\n").replace('\r', '\n');

	result.codec = ending;
	result.ok	 = true;
	if(!list) {
		result.info = cleaned(text);
		return;
	}

	QStringList names;
	int			count = 0;
	const QStringList lines = text.split('\n');
	const auto quoted = [](const QString &line) { return line.section(' ', 1).trimmed().remove('"'); };
	for(const QString &raw : lines) {
		const QString line = raw.trimmed();
		QString		  name;
		if(ending == "cue") {
			if(line.startsWith("TRACK ")) count++;
			if(line.startsWith("TITLE ") && (count == 0)) result.album = quoted(line);
			if(line.startsWith("PERFORMER ") && (count == 0)) result.author = quoted(line);
			if(line.startsWith("TITLE ") && (count > 0)) name = quoted(line);
		} else if(ending == "pls") {
			if(!line.startsWith("File", Qt::CaseInsensitive) || !line.contains('=')) continue;
			count++;
			name = line.section('=', 1);
		} else {
			if(line.isEmpty() || line.startsWith('#')) continue;
			count++;
			name = line;
		}
		if(!name.isEmpty() && (names.size() < MaxNames)) names << name.section('/', -1).section('\\', -1);
	}
	result.info = cleaned(Text::tr("%n entry(s)", nullptr, count) + '\n' + names.join('\n'));
}

namespace {

// The directory at the end of a ZIP file, and single small files out of it
class Zip
{
	public:
		struct File {
			QString name;
			quint64 packed	 = 0;
			quint64 unpacked = 0;
			quint64 offset	 = 0;
			quint16 method	 = 0;
		};

		explicit Zip(QIODevice *device) : mDevice(device) {}

		bool			   open(const StopFunction &stop);
		const QList<File> &files() const { return mFiles; }		// without folders
		QByteArray		   content(const QString &name);

	private:
		QIODevice  *mDevice;
		QList<File> mFiles;
		quint64		mShift = 0;		// may wrap around

		QByteArray readAt(quint64 offset, quint64 size)
		{
			if((offset > static_cast<quint64>(mDevice->size())) || !mDevice->seek(static_cast<qint64>(offset))) return QByteArray();
			return mDevice->read(static_cast<qint64>(qMin<quint64>(size, mDevice->size() - offset)));
		}
};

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
		file.method	  = word(data, i + 10);
		file.packed	  = dword(data, i + 20);
		file.unpacked = dword(data, i + 24);
		file.offset	  = dword(data, i + 42);
		const int name = word(data, i + 28), extra = word(data, i + 30), comment = word(data, i + 32);
		const QByteArray raw = data.mid(i + 46, name);
		file.name = decoded(raw, true);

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
	for(const File &file : std::as_const(mFiles)) {
		if(file.name != name) continue;
		// only the start of a large one
		const quint64	 offset = file.offset + mShift;
		const QByteArray header = readAt(offset, 30);
		if(dword(header, 0) != 0x04034b50) return QByteArray();
		const QByteArray packed = readAt(offset + 30 + word(header, 26) + word(header, 28), qMin<quint64>(file.packed, MaxUnpacked));
		if(file.method == 0) return packed;
		if(file.method != 8) return QByteArray();

		QByteArray result(static_cast<qsizetype>(qMin<quint64>(file.unpacked, MaxUnpacked)), '\0');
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

	return QByteArray();
}

// title and author have the same names everywhere, only in different places
void readProperties(const QByteArray &data, MediaResult &result, const StopFunction &stop)
{
	QXmlStreamReader xml(data);
	QStringList		 authors;

	while(!xml.atEnd() && !stop()) {
		if(xml.readNext() != QXmlStreamReader::StartElement) continue;
		const QString name = xml.name().toString();
		if((name == "title") && result.title.isEmpty()) result.title = xml.readElementText(QXmlStreamReader::SkipChildElements).simplified().left(300);
		else if((name == "creator") || (name == "initial-creator")) authors << xml.readElementText(QXmlStreamReader::SkipChildElements).simplified().left(300);
		else if((name == "Pages") || (name == "Slides")) result.pages = qMax(0, xml.readElementText(QXmlStreamReader::SkipChildElements).toInt());
		else if(name == "document-statistic") {
			for(const QXmlStreamAttribute &attribute : xml.attributes()) if(attribute.name() == QString("page-count")) result.pages = qMax(0, attribute.value().toInt());
		}
	}
	authors.removeAll(QString());
	authors.removeDuplicates();
	if(result.author.isEmpty()) result.author = authors.mid(0, 5).join(", ");
}

// A field of a TAR header
QByteArray field(const QByteArray &header, int at, int size)
{
	const QByteArray value	 = header.mid(at, size);
	const qsizetype	 end = value.indexOf('\0');
	return (end < 0) ? value : value.left(end);
}

bool isTarHeader(const QByteArray &header)
{
	if(header.mid(257, 5) == "ustar") return true;

	int sum = 8 * ' ';		// the sum itself counts as spaces
	for(int i = 0; i < 512; i++) if((i < 148) || (i >= 156)) sum += static_cast<uchar>(header.at(i));

	bool ok = false;
	return (field(header, 148, 8).trimmed().toInt(&ok, 8) == sum) && ok;
}

// -1 if it makes no sense
qint64 tarSize(const QByteArray &header, qint64 limit)
{
	if(!(static_cast<uchar>(header.at(124)) & 0x80)) {
		const QByteArray digits = field(header, 124, 12).trimmed();
		bool			 ok		= digits.isEmpty();
		const qint64	 size	= ok ? 0 : digits.toLongLong(&ok, 8);
		return (ok && (size >= 0) && (size <= limit)) ? size : -1;
	}

	// 8 GB and more
	qint64 size = static_cast<uchar>(header.at(124)) & 0x7f;
	for(int i = 125; i < 136; i++) {
		if(size > limit / 256) return -1;
		size = size * 256 + static_cast<uchar>(header.at(i));
	}
	return (size <= limit) ? size : -1;
}

// "27 path=folder/name\n" among others
QByteArray paxPath(const QByteArray &data)
{
	for(qsizetype at = 0; at < data.size();) {
		const qsizetype space = data.indexOf(' ', at);
		if(space < 0) break;
		const qsizetype length = data.mid(at, space - at).toInt();
		if((length <= space - at + 1) || (length > data.size() - at)) break;
		const QByteArray entry = data.mid(space + 1, length - (space - at) - 2);
		if(entry.startsWith("path=")) return entry.mid(5);
		at += length;
	}
	return QByteArray();
}

} // namespace

void OfficeReader::readOffice(QIODevice *device, const QString &ending, MediaResult &result, const StopFunction &stop)
{
	Zip zip(device);

	result.codec = ending;
	if(!zip.open(stop)) {
		result.error = Text::tr("The file is damaged");
		return;
	}

	if(ending == "epub") {
		QXmlStreamReader xml(zip.content("META-INF/container.xml"));
		while(!xml.atEnd() && !stop()) {
			if((xml.readNext() == QXmlStreamReader::StartElement) && (xml.name() == QString("rootfile"))) {
				readProperties(zip.content(xml.attributes().value("full-path").toString()), result, stop);
				break;
			}
		}
	} else if(ending.startsWith('o')) {
		readProperties(zip.content("meta.xml"), result, stop);
	} else {
		readProperties(zip.content("docProps/core.xml"), result, stop);
		readProperties(zip.content("docProps/app.xml"), result, stop);
	}
	result.ok = true;
}

void OfficeReader::readArchive(QIODevice *device, const QString &ending, MediaResult &result, const StopFunction &stop)
{
	QStringList names;
	qint64		count = 0;

	result.codec = ending;
	if(ending == "tar") {
		// every file has its header right before it; not endlessly, each may be a
		// way for the head of the disk
		const qint64 end	 = device->size();
		qint64		 at		 = 0;
		int			 headers = 0;
		bool		 more	 = false;
		QByteArray	 longName;
		while((at < end) && device->seek(at)) {
			const QByteArray header = device->read(512);
			if((header.size() == 512) && (header.count('\0') == 512)) break;		// the regular end
			const bool valid = (header.size() == 512) && isTarHeader(header);
			if((headers == 0) && !valid) {
				result.error = Text::tr("The file is damaged");
				return;
			}
			const qint64 size = valid ? tarSize(header, end) : -1;
			if((size < 0) || (count >= 200) || (headers++ >= MaxHeaders) || stop()) {
				more = true;
				break;
			}

			const char type = header.at(156);
			if((type == 'L') || (type == 'x')) {		// a long name for the next one
				const QByteArray data = device->read(qMin<qint64>(size, 64 * 1024));
				const QByteArray name = (type == 'L') ? field(data, 0, static_cast<int>(data.size())) : paxPath(data);
				if(!name.isEmpty()) longName = name;
			} else {
				QByteArray name = field(header, 0, 100);
				if(header.mid(257, 6) == QByteArray("ustar\0", 6)) {
					const QByteArray folder = field(header, 345, 155);
					if(!folder.isEmpty()) name = folder + '/' + name;
				}
				if(!longName.isEmpty()) name = longName;
				longName.clear();
				if(((type == '0') || (type == '\0') || (type == '7')) && !name.endsWith('/')) {
					count++;
					if(names.size() < MaxNames) names << decoded(name);
				}
			}
			at += 512 + (size + 511) / 512 * 512;
		}
		result.info = cleaned((more ? Text::tr("more than %n file(s)", nullptr, static_cast<int>(count)) : Text::tr("%n file(s)", nullptr, static_cast<int>(count))) + '\n' + names.join('\n'));
	} else {
		Zip zip(device);
		if(!zip.open(stop)) {
			result.error = Text::tr("The file is damaged");
			return;
		}
		count = zip.files().size();
		for(const Zip::File &file : zip.files().mid(0, MaxNames)) names << file.name;
		result.info = cleaned(Text::tr("%n file(s)", nullptr, static_cast<int>(count)) + '\n' + names.join('\n'));
	}
	result.ok = true;
}
