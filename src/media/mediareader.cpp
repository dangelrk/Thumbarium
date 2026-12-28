// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "mediareader.h"

#include "folderlisting.h"

#include "comicreader.h"
#include "contenttype.h"
#include "documentreader.h"
#include "officereader.h"
#include "photometadata.h"
#include "rawreader.h"
#include "videoreader.h"

#include <QBuffer>
#include <QColorSpace>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QTransform>
#include <QtEndian>

static const qint64 MaxPhotoInMemory = 1024LL * 1024 * 1024;
static const qint64 MaxCoverPixels	 = 50000000;
static const qint64 LargePixels		 = 64000000;	// only one at a time from here on
static const int	MaxScans		 = 500;			// of a JPEG, cameras and programs make about ten

namespace {

// The turn on the drive, given back at the end or as soon as everything is in memory
class Turn
{
	public:
		explicit Turn(const ReadOptions &options) : mOptions(options), mHeld(!options.begin || options.begin()) {}
		~Turn() { release(); }

		Turn(const Turn &) = delete;
		Turn &operator=(const Turn &) = delete;

		bool isHeld() const { return mHeld; }
		void release()
		{
			if(mHeld && mOptions.end) mOptions.end();
			mHeld = false;
		}
		// Waits until no other one needs so much memory. Never with the turn in the hand: who
		// is about to read a large file waits for it. False if it was cancelled.
		bool large()
		{
			if(!mOptions.large) return true;
			release();
			if(!mOptions.large()) return false;
			mHeld = !mOptions.begin || mOptions.begin();
			return mHeld;
		}

	private:
		const ReadOptions &mOptions;
		bool			   mHeld;
};

// Notices if the drive fails in between. The readers may go on with what they have.
class Original final : public QFile
{
	public:
		using QFile::QFile;

		bool hasFailed() const { return mFailed; }

	protected:
		qint64 readData(char *data, qint64 size) override
		{
			const qint64 count = QFile::readData(data, size);
			mFailed			   = mFailed || (count < 0);
			return count;
		}

	private:
		bool mFailed = false;
};

} // namespace

// Short fingerprint: SHA-1 over the size and the first 64 KiB, of photos and
// documents also the last ones: they are in memory anyway, elsewhere it would be
// one more way for the head of a disk. Equal fingerprints make two files
// candidates for being the same, not proof of it.
static QByteArray fingerprint(QIODevice *device, bool withEnd)
{
	const qint64	   block = 64 * 1024;
	const qint64	   size	 = device->size();
	QCryptographicHash hash(QCryptographicHash::Sha1);

	hash.addData(QByteArray::number(size));
	if(!device->seek(0)) return QByteArray();
	QByteArray part = device->read(block);
	if(part.size() != qMin(block, size)) return QByteArray();		// not readable, better none than a wrong one
	hash.addData(part);
	if(withEnd && (size > block)) {
		const qint64 start = qMax(block, size - block);
		if(!device->seek(start)) return QByteArray();
		part = device->read(size - start);
		if(part.size() != size - start) return QByteArray();
		hash.addData(part);
	}
	device->seek(0);

	return hash.result();
}

QList<QByteArray> MediaReader::fingerprints(QIODevice *device)
{
	return {fingerprint(device, false), fingerprint(device, true)};
}

// A transport stream has the byte 0x47 at the start of every packet, but a
// recording may begin in the middle of one. Packets have 188 bytes, on Blu-ray
// and in some recorders 192 or 204.
static bool isTransportStream(const QByteArray &data)
{
	for(const int length : {188, 192, 204}) {
		for(int start = 0; start < length; start++) {
			int packets = 0;
			for(qsizetype i = start; (i < data.size()) && (data.at(i) == '\x47'); i += length) packets++;
			if((packets >= 3) && (start + static_cast<qsizetype>(packets) * length >= data.size())) return true;
		}
	}

	return false;
}

QByteArray MediaReader::toJpeg(const QImage &image, int quality)
{
	QByteArray data;
	QBuffer	   buffer(&data);
	QImage	   opaque = image;

	if(image.hasAlphaChannel()) {
		opaque = QImage(image.size(), QImage::Format_RGB32);
		opaque.fill(Qt::white);
		QPainter(&opaque).drawImage(0, 0, image);
	}

	return opaque.save(&buffer, "JPG", quality) ? data : QByteArray();
}

MediaPreview MediaReader::makePreview(const QImage &image, MediaPreview::Kind kind, int maxSide, int quality)
{
	MediaPreview preview;
	QImage		 scaled = image;

	// never enlarge
	if(qMax(image.width(), image.height()) > maxSide) {
		scaled = image.scaled(maxSide, maxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	}

	preview.kind = kind;
	preview.size = scaled.size();
	preview.jpeg = toJpeg(scaled, quality);

	return preview;
}

// Stores both sizes of a photo or page
static void addPreviews(QImage image, MediaResult &result, const MediaSettings &settings)
{
	if(image.isNull()) return;

	if(image.colorSpace().isValid() && (image.colorSpace() != QColorSpace(QColorSpace::SRgb))) {
		image.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
	}

	const MediaPreview large = MediaReader::makePreview(image, MediaPreview::Large, settings.previewSize, settings.quality);
	result.previews << MediaReader::makePreview(image, MediaPreview::Thumb, settings.thumbSize, settings.quality) << large;
	result.error.clear();
	result.ok = !large.jpeg.isEmpty();
}

// Qt cannot be interrupted while it reads a picture. A drawing can keep it busy for
// ever and may even show other files of this computer, so it is none for us. To be
// asked first, already the size makes Qt read the whole drawing.
static bool isPicture(const QImageReader &reader)
{
	const QByteArray format = reader.format();

	return !format.startsWith("svg") && (format != "pdf");
}

// How often a JPEG goes over the whole picture, 0 if it is none. A small file can do so
// a hundred thousand times.
static int jpegScans(QIODevice *device)
{
	const QBuffer *buffer = qobject_cast<QBuffer *>(device);
	int			   scans  = 0;

	if(device->peek(2) != "\xff\xd8") return 0;
	if(buffer == nullptr) return 2;		// too large for the memory, nobody knows
	const QByteArray &data = buffer->data();

	const auto byte = [&data](qsizetype i) { return static_cast<uchar>(data.at(i)); };
	qsizetype  i	= 2;
	while(((i = data.indexOf('\xff', i)) >= 0) && (i + 3 < data.size())) {
		const uchar code = byte(i + 1);
		if((code == 0x00) || (code == 0xff) || (code == 0x01) || ((code >= 0xd0) && (code <= 0xd8))) {
			i++;		// the picture itself, or filling
			continue;
		}
		if(code == 0xd9) break;		// what follows is no part of it
		if((code == 0xda) && (++scans > MaxScans)) break;
		i += 2 + qMax(2, (byte(i + 2) << 8) | byte(i + 3));
	}
	return scans;
}

QImage MediaReader::decode(const QByteArray &data, int side)
{
	QByteArray copy = data;
	QBuffer	   buffer(&copy);

	buffer.open(QIODevice::ReadOnly);
	QImageReader reader(&buffer);
	reader.setDecideFormatFromContent(true);
	const int scans = jpegScans(&buffer);
	if(!isPicture(reader) || (scans > MaxScans)) return QImage();
	const QSize size = reader.size();
	if(!size.isValid()) return QImage();
	const bool smaller = (side > 0) && (qMax(size.width(), size.height()) > side) && (reader.format() == "jpeg");
	// an ordinary JPEG gets smaller while it is decoded
	if((!smaller || (scans != 1)) && (static_cast<qint64>(size.width()) * size.height() > MaxCoverPixels)) return QImage();
	if(smaller) reader.setScaledSize(size.scaled(side, side, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));

	return reader.read();
}

// Its first bytes are those of a cursor for Windows, so nobody recognizes it by its content
static bool isTarga(QIODevice *device)
{
	const QByteArray head = device->peek(18);

	if(head.size() < 18) return false;
	const auto byte = [&head](int i) { return static_cast<uchar>(head.at(i)); };
	const int  type = byte(2) & ~8, depth = byte(16);
	return (byte(1) <= 1) && (type >= 1) && (type <= 3) && ((byte(2) & 0xf0) == 0) && ((byte(12) | byte(13)) != 0) && ((byte(14) | byte(15)) != 0)
		   && ((depth == 8) || (depth == 15) || (depth == 16) || (depth == 24) || (depth == 32));
}

void MediaReader::readImage(QIODevice *device, MediaResult &result, const MediaSettings &settings, const StopFunction &stop, const ReadOptions &options)
{
	QImageReader reader(device);
	QImage		 image;

	reader.setDecideFormatFromContent(true);	// a PNG may be called .jpg
	reader.setAutoTransform(true);				// EXIF orientation
	const int scans = jpegScans(device);
	if(!isPicture(reader) || (scans > MaxScans)) {
		result.error = QCoreApplication::translate("MediaReader", "This is not a picture that can be shown");
		return;
	}

	QSize size = reader.size();
	if(size.isValid()) {
		// JPEG decodes to a reduced size much faster; keep a reserve for quality
		QSize	  wanted = size;
		const int side	 = settings.previewSize * 2;
		if(qMax(size.width(), size.height()) > side) {
			wanted.scale(side, side, Qt::KeepAspectRatio);
			reader.setScaledSize(wanted.expandedTo(QSize(1, 1)));
		}
		if(reader.transformation() & QImageIOHandler::TransformationRotate90) size.transpose();
	}
	// An ordinary JPEG gets smaller while it is decoded. All others are in memory as a
	// whole, and a small file may well be a picture of several gigabytes.
	const bool large = (scans != 1) && (static_cast<qint64>(size.width()) * size.height() > LargePixels);
	if(large && options.large && !options.large()) return;

	result.codec = QString::fromLatin1(reader.format());
	if(reader.read(&image)) {
		result.width  = size.isValid() ? size.width() : image.width();
		result.height = size.isValid() ? size.height() : image.height();
	} else {
		result.error = reader.errorString();
		device->seek(0);
		image = VideoReader::readImage(device, result, stop, large ? ReadOptions() : options);
	}

	addPreviews(image, result, settings);
}

// A damaged picture does not make the music unreadable
static void readCover(QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop, const ReadOptions &options)
{
	MediaResult cover;
	QBuffer		buffer(&data);
	buffer.open(QIODevice::ReadOnly);

	// many threads do this at the same time, and a small file may claim a huge picture
	QImageReader reader(&buffer);
	reader.setDecideFormatFromContent(true);
	if(!isPicture(reader)) return;
	const QSize size = reader.size();
	if(!size.isValid() || (static_cast<qint64>(size.width()) * size.height() > MaxCoverPixels)) return;

	buffer.seek(0);
	MediaReader::readImage(&buffer, cover, settings, stop, options);
	if(cover.ok) result.previews = cover.previews;
}

// The small picture in the first part of the file. Not every camera or program
// stores one, and some only a tiny one.
static bool readSmall(const QByteArray &start, MediaResult &result, const MediaSettings &settings)
{
	QByteArray thumb;
	int		   orientation = 1;
	PhotoMetadata::read(start, result, &thumb, &orientation);

	QImage image = MediaReader::decode(thumb);
	if(qMax(image.width(), image.height()) < 120) return false;

	QByteArray	 data = start;
	QBuffer		 buffer(&data);
	buffer.open(QIODevice::ReadOnly);
	QImageReader reader(&buffer);
	reader.setDecideFormatFromContent(true);
	if(!isPicture(reader)) return false;
	QSize size = reader.size();
	if(!size.isValid()) return false;

	// cameras store 4:3 with black bars, whatever shape the photo has
	const QSize shape = size.scaled(image.size(), Qt::KeepAspectRatio);
	if(!shape.isEmpty()) image = image.copy(QRect(QPoint((image.width() - shape.width()) / 2, (image.height() - shape.height()) / 2), shape));

	const bool	mirrored = (orientation == 2) || (orientation == 4) || (orientation == 5) || (orientation == 7);
	const qreal angle	 = ((orientation == 3) || (orientation == 4)) ? 180.0 : ((orientation == 6) || (orientation == 7)) ? 90.0 : ((orientation == 5) || (orientation == 8)) ? 270.0 : 0.0;
	if(mirrored) image = image.transformed(QTransform().scale(-1.0, 1.0));
	if(angle != 0.0) image = image.transformed(QTransform().rotate(angle));
	if(orientation > 4) size.transpose();

	result.codec	= QString::fromLatin1(reader.format());
	result.width	= size.width();
	result.height	= size.height();
	result.previews = {MediaReader::makePreview(image, MediaPreview::Thumb, settings.thumbSize, settings.quality)};
	result.partial	= true;
	result.ok		= true;

	return true;
}

static MediaResult readFile(Original &file, Turn &turn, FileType::Generic &type, const SettingsFunction &settingsFor, const StopFunction &stop, const ReadOptions &options)
{
	const QString fileName = file.fileName();
	MediaResult	  result;

	const QString ending = FileType::suffix(QFileInfo(fileName).fileName());
	if((file.size() == 0) && ((type == FileType::GT_TEXT) || ending.isEmpty())) {
		result.ok		   = true;		// that is what is in it
		result.notMedia	   = ending.isEmpty();
		result.fingerprint = fingerprint(&file, false);
		return result;
	}
	if(file.size() == 0) {
		result.error = QCoreApplication::translate("MediaReader", "The file is empty");
		return result;
	}

	// .ts is also used for TypeScript and Qt translations
	const bool		 ambiguous = (type == FileType::GT_VIDEO) && fileName.endsWith(".ts", Qt::CaseInsensitive);
	const QByteArray start	   = ambiguous ? file.peek(2048) : QByteArray();
	if(!start.isEmpty() && !isTransportStream(start)) {
		result.notMedia	   = true;
		result.fingerprint = fingerprint(&file, false);
		result.ok		   = true;
		return result;
	}

	bool module = false;
	if(ContentType::isDoubtful(ending)) {
		const QByteArray head = file.peek(ContentType::HeadSize);
		type   = ContentType::of(head, ending);
		module = (type == FileType::GT_AUDIO) && ContentType::isModule(head) && !head.startsWith("FORM");
		if((type == FileType::GT_UNKNOWN) && !head.isEmpty()) {
			result.notMedia	   = true;
			result.fingerprint = fingerprint(&file, false);
			result.ok		   = true;
			return result;
		}
	}

	const MediaSettings settings = settingsFor(type);
	if(options.quick && (type == FileType::GT_IMAGE)) {
		const QByteArray head = file.read(256 * 1024);
		if((file.size() > 512 * 1024) && (head.size() == 256 * 1024) && readSmall(head, result, settings)) {
			result.fingerprint = QCryptographicHash::hash(QByteArray::number(file.size()) + head.left(64 * 1024), QCryptographicHash::Sha1);
			return result;
		}
		result = MediaResult();
		file.seek(0);
	}
	if(type == FileType::GT_RAWIMAGE) {
		// nearly all have a good picture inside, a small part of the file
		QImage image = RawReader::readEmbedded(&file, result, settings, stop);
		if(file.hasFailed()) image = QImage();		// LibRaw does not mind if half of it is missing
		const QByteArray head = (image.isNull() || !file.seek(0)) ? QByteArray() : file.read(1024 * 1024);
		if(!head.isEmpty() && (head.size() == qMin<qint64>(file.size(), 1024 * 1024))) {
			turn.release();
			PhotoMetadata::read(head, result);		// replaces what LibRaw found
			// Fujifilm has it in the picture, whose end is missing here
			if(head.startsWith("FUJIFILMCCD-RAW") && (head.size() > 88)) PhotoMetadata::read(head.mid(qFromBigEndian<quint32>(head.constData() + 84)), result);
			result.fingerprint = QCryptographicHash::hash(QByteArray::number(file.size()) + head.left(64 * 1024), QCryptographicHash::Sha1);
			addPreviews(image, result, settings);
			return result;
		}
		result = MediaResult();
		file.seek(0);
	}

	// Photos are read once from front to back, which suits a CD much better
	// than jumping around in the file
	QByteArray data;
	QBuffer	   buffer(&data);
	QIODevice *device = &file;
	const bool rar	 = (type == FileType::GT_COMIC) && ComicReader::isRar(file.peek(8));
	ComicReader::Excerpt comic;
	if(rar) {
		comic = ComicReader::excerptRar(&file, stop, [&turn] { return turn.large(); });
		if(!turn.isHeld()) return result;
		if(stop()) return result;
		file.seek(0);
	}
	// of a damaged one the library may find more, if it gets everything
	const bool damaged = rar && !comic.complete && !comic.locked && (file.size() <= MaxPhotoInMemory);
	if(damaged && (file.size() > ComicReader::Large) && !turn.large()) return result;
	const bool whole = damaged || (type == FileType::GT_IMAGE) || (type == FileType::GT_RAWIMAGE) || (type == FileType::GT_DOCUMENT) || (type == FileType::GT_FONT);
	if(whole && (file.size() <= MaxPhotoInMemory)) {
		// in portions, a CD needs long enough for a large photo to be cancelled
		data.reserve(file.size());
		while((data.size() < file.size()) && !stop()) {
			const QByteArray part = file.read(1024 * 1024);
			if(part.isEmpty()) break;
			data += part;
		}
		if(data.size() != file.size()) {
			result.error = file.errorString();
			return result;
		}
		buffer.open(QIODevice::ReadOnly);
		device = &buffer;
		turn.release();
	}

	result.fingerprint = fingerprint(device, device == &buffer);
	device->seek(0);		// a film with a scratch may still have good pictures

	switch(type) {
		case FileType::GT_IMAGE:
			if((ending == "tga") && !data.isEmpty() && isTarga(device)) addPreviews(VideoReader::readTarga(data, result, options), result, settings);
			else									 MediaReader::readImage(device, result, settings, stop, options);
			PhotoMetadata::read(data, result);
			break;
		case FileType::GT_VIDEO:
			VideoReader::read(device, result, settings, stop, options.times, options.progress);
			break;
		case FileType::GT_RAWIMAGE:
			if(data.isEmpty()) {
				result.error = QCoreApplication::translate("MediaReader", "The file is too large");
			} else {
				addPreviews(RawReader::read(data, result, settings, stop), result, settings);
				PhotoMetadata::read(data, result);
			}
			break;
		case FileType::GT_DOCUMENT:
			if(data.isEmpty()) result.error = QCoreApplication::translate("MediaReader", "The file is too large");
			else			   addPreviews(DocumentReader::read(data, result, settings, stop), result, settings);
			break;
		case FileType::GT_COMIC: {
			QByteArray page;
			if(!rar) {
				page = ComicReader::readZip(device, result, stop);
			} else if(!damaged) {
				turn.release();
				result.codec = "cbr";
				result.pages = comic.complete ? comic.pages : 0;
				if(comic.locked)				result.error = QCoreApplication::translate("MediaReader", "The comic is protected with a password");
				else if(comic.tooLarge)			result.error = QCoreApplication::translate("MediaReader", "The file is too large");
				else if(comic.complete && (comic.pages == 0)) result.error = QCoreApplication::translate("MediaReader", "There are no pictures in the comic");
				else if(comic.data.isEmpty())	result.error = QCoreApplication::translate("MediaReader", "The comic is damaged or of a kind that cannot be read");
				if(!result.error.isEmpty()) break;
				const int pages = result.pages;		// the excerpt has fewer
				page		 = DocumentReader::readComic(comic.data, result, settings, stop);
				result.pages = pages;
				comic.data	 = QByteArray();
			} else {
				page = DocumentReader::readComic(data, result, settings, stop);
			}
			turn.release();
			buffer.close();
			data = QByteArray();		// the picture may need the room
			if(!page.isEmpty()) ComicReader::show(page, result, settings, stop, options);
			break;
		}
		case FileType::GT_FONT:
			if(data.isEmpty()) result.error = QCoreApplication::translate("MediaReader", "The file is too large");
			else			   DocumentReader::readFont(data, result, settings, stop);
			break;
		case FileType::GT_AUDIO:
			if(module) {
				ContentType::readModule(device, result);
				break;
			}
			data = VideoReader::readAudio(device, result, stop, options);
			turn.release();
			if(!data.isEmpty()) readCover(data, result, settings, stop, options);
			break;
		case FileType::GT_TEXT:
			OfficeReader::readText(device, ending, result);
			break;
		case FileType::GT_OFFICE:
			OfficeReader::readOffice(device, ending, result, stop);
			break;
		case FileType::GT_ARCHIVE:
			OfficeReader::readArchive(device, ending, result, stop);
			break;
		case FileType::GT_UNKNOWN:
			result.ok = true;
			break;
	}

	if(!result.ok && result.error.isEmpty()) result.error = QCoreApplication::translate("MediaReader", "The file could not be read");

	return result;
}

MediaResult MediaReader::read(const QString &fileName, FileType::Generic type, const SettingsFunction &settingsFor, const StopFunction &stop, const ReadOptions &options)
{
	Original	file(fileName);
	Turn		turn(options);
	MediaResult result;

	if(!turn.isHeld()) return result;		// cancelled
	if(!FolderListing::isReachable(fileName)) {
		result.error = QCoreApplication::translate("MediaReader", "Windows cannot open files or folders whose names end with a dot");
		return result;
	}

	if(!file.open(QIODevice::ReadOnly)) {
		result.error  = file.errorString();
		result.unread = true;
		return result;
	}
	result		  = readFile(file, turn, type, settingsFor, stop, options);
	result.unread = file.hasFailed();
	result.type	  = result.notMedia ? FileType::GT_UNKNOWN : type;

	return result;
}
