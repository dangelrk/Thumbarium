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
static const qint64 MaxUnpacked	 = 4 * 1024 * 1024;

namespace {
struct Text {
	Q_DECLARE_TR_FUNCTIONS(OfficeReader)
};
}

static QString decoded(const QByteArray &data)
{
	const auto encoding = QStringConverter::encodingForData(data);
	if(encoding) return QStringDecoder(*encoding).decode(data);

	// the end may lie in the middle of a character
	for(int cut = 0; cut < ((data.size() >= TextStart) ? 4 : 1); cut++) {
		QStringDecoder decoder(QStringConverter::Utf8, QStringConverter::Flag::Stateless);
		const QString  text = decoder.decode(QByteArrayView(data).chopped(cut));
		if(!decoder.hasError()) return text;
	}
	return QString::fromLatin1(data);
}

static QString cleaned(const QString &text)
{
	QString result;

	for(const QChar c : text) {
		if(result.size() >= MaxInfo) break;
		if((c == '\n') || (c == '\t') || c.isPrint()) result += (c == '\t') ? QChar(' ') : c;
	}
	return result.trimmed();
}

void OfficeReader::readText(QIODevice *device, const QString &ending, MediaResult &result)
{
	const bool		 list = (ending == "m3u") || (ending == "m3u8") || (ending == "pls") || (ending == "cue");
	const QByteArray data = device->read(list ? 1024 * 1024 : TextStart);
	const QString	 text = decoded(data);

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
	const qsizetype	 at	   = end.lastIndexOf(QByteArray("PK\5\6", 4));
	if(at < 0) return false;

	quint64 length = dword(end, at + 12), offset = dword(end, at + 16);
	if((length == 0xffffffff) || (offset == 0xffffffff)) {		// more than 4 GB
		if((at < 20) || (dword(end, at - 20) != 0x07064b50)) return false;
		const QByteArray large = readAt(qword(end, at - 12), 56);
		if(dword(large, 0) != 0x06064b50) return false;
		length = qword(large, 40);
		offset = qword(large, 48);
	}
	if(length > MaxDirectory) return false;

	const QByteArray data = readAt(offset, length);
	for(qsizetype i = 0; (i + 46 <= data.size()) && (dword(data, i) == 0x02014b50) && !stop();) {
		File file;
		file.method	  = word(data, i + 10);
		file.packed	  = dword(data, i + 20);
		file.unpacked = dword(data, i + 24);
		file.offset	  = dword(data, i + 42);
		const int name = word(data, i + 28), extra = word(data, i + 30), comment = word(data, i + 32);
		const QByteArray raw = data.mid(i + 46, name);
		file.name = decoded(raw);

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
		if((file.packed > MaxUnpacked) || (file.unpacked > MaxUnpacked)) return QByteArray();
		const QByteArray header = readAt(file.offset, 30);
		if(dword(header, 0) != 0x04034b50) return QByteArray();
		const QByteArray packed = readAt(file.offset + 30 + word(header, 26) + word(header, 28), file.packed);
		if(file.method == 0) return packed;
		if(file.method != 8) return QByteArray();

		QByteArray result(static_cast<qsizetype>(file.unpacked), '\0');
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
void readProperties(const QByteArray &data, MediaResult &result)
{
	QXmlStreamReader xml(data);
	QStringList		 authors;

	while(!xml.atEnd()) {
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
		while(!xml.atEnd()) {
			if((xml.readNext() == QXmlStreamReader::StartElement) && (xml.name() == QString("rootfile"))) {
				readProperties(zip.content(xml.attributes().value("full-path").toString()), result);
				break;
			}
		}
	} else if(ending.startsWith('o')) {
		readProperties(zip.content("meta.xml"), result);
	} else {
		readProperties(zip.content("docProps/core.xml"), result);
		readProperties(zip.content("docProps/app.xml"), result);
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
		qint64 at	= 0;
		bool   more = false;
		while(!stop() && device->seek(at)) {
			const QByteArray header = device->read(512);
			if((header.size() < 512) || (header.at(0) == '\0')) break;
			if((count == 0) && !header.mid(257, 5).startsWith("ustar")) {
				result.error = Text::tr("The file is damaged");
				return;
			}
			if(count >= 200) {
				more = true;
				break;
			}
			bool ok = false;
			const qint64 size = header.mid(124, 11).trimmed().toLongLong(&ok, 8);
			if((header.at(156) == '0') || (header.at(156) == '\0')) {
				count++;
				if(names.size() < MaxNames) names << decoded(QByteArray(header.constData(), qstrnlen(header.constData(), 100)));
			}
			if(!ok || (size < 0)) break;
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
