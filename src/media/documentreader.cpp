// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "documentreader.h"

#include "comicreader.h"
#include "fontsheet.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QElapsedTimer>
#include <QProcess>
#include <QThread>

#include <clocale>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <tlhelp32.h>
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

extern "C" {
#include <mupdf/fitz.h>
}

static const char	  HelperArgument[] = "--thumbarium-read-document";
static const quint32  Magic			   = 0x54686450;
static const size_t	  MemoryLimit	   = size_t(1) << 30;		// for MuPDF, on top of the file itself
static const qint64	  PieceSize		   = 4 * 1024 * 1024;
static const int	  HelperTimeout	   = 5 * 60 * 1000;		// if the program that waits for it is gone

namespace
{
	enum Kind {
		Document,
		Font,
		Comic
	};

	// Plain data only: MuPDF reports errors with longjmp(), which would skip
	// destructors
	struct Page {
		int		   count	= 0;
		float	   width	= 0.0f;		// points
		float	   height	= 0.0f;
		bool	   locked	= false;
		char	   title[1024]	= "";
		char	   author[1024] = "";
		char	   error[256]	= "";
		fz_pixmap *pixmap	= nullptr;
		fz_pixmap *small	= nullptr;		// of a font
	};
}

// MuPDF asks for memory here and reports an error if it gets none. The size is
// kept in front of each block; only one thread uses it.
static const size_t BlockHeader = 16;

static void *allocate(void *user, size_t size)
{
	size_t &used = *static_cast<size_t *>(user);
	if((size > MemoryLimit) || (used + size > MemoryLimit)) return nullptr;

	char *block = static_cast<char *>(std::malloc(size + BlockHeader));
	if(block == nullptr) return nullptr;
	std::memcpy(block, &size, sizeof(size));
	used += size;
	return block + BlockHeader;
}

static void release(void *user, void *memory)
{
	if(memory == nullptr) return;

	char  *block = static_cast<char *>(memory) - BlockHeader;
	size_t size	 = 0;
	std::memcpy(&size, block, sizeof(size));
	*static_cast<size_t *>(user) -= size;
	std::free(block);
}

static void *reallocate(void *user, void *memory, size_t size)
{
	if(memory == nullptr) return allocate(user, size);
	if(size == 0) {
		release(user, memory);
		return nullptr;
	}

	size_t &used  = *static_cast<size_t *>(user);
	char   *block = static_cast<char *>(memory) - BlockHeader;
	size_t	old	  = 0;
	std::memcpy(&old, block, sizeof(old));
	if((size > MemoryLimit) || (used - old + size > MemoryLimit)) return nullptr;

	block = static_cast<char *>(std::realloc(block, size + BlockHeader));
	if(block == nullptr) return nullptr;
	std::memcpy(block, &size, sizeof(size));
	used = used - old + size;
	return block + BlockHeader;
}

static void quiet(void *, const char *)
{
}

// Looks what is on a page without drawing it
struct Finder {
	fz_device  super;
	fz_cookie *cookie;
	bool	   drawn;		// text or lines, they are sharp in any size
	float	   density;		// of the best picture, pixels per point
};

static void foundDrawing(fz_device *device)
{
	Finder *finder = reinterpret_cast<Finder *>(device);

	finder->drawn		  = true;
	finder->cookie->abort = 1;		// that is all there is to know
}

static void foundImage(fz_device *device, const fz_image *image, const fz_matrix &place)
{
	Finder	   *finder = reinterpret_cast<Finder *>(device);
	const float width = std::hypot(place.a, place.b), height = std::hypot(place.c, place.d);

	if((width > 0.0f) && (height > 0.0f)) finder->density = fz_max(finder->density, fz_max(static_cast<float>(image->w) / width, static_cast<float>(image->h) / height));
}

// How far a page can grow before its pictures are enlarged, 0 if there is no limit
static float largestScale(fz_context *ctx, fz_page *page)
{
	fz_cookie cookie = {};
	Finder	 *finder = nullptr;
	float	  result = 0.0f;

	fz_var(finder);
	fz_var(result);
	fz_try(ctx) {
		finder		   = fz_new_derived_device(ctx, Finder);
		finder->cookie = &cookie;
		fz_device &device		= finder->super;
		device.fill_path		= [](fz_context *, fz_device *dev, const fz_path *, int, fz_matrix, fz_colorspace *, const float *, float, fz_color_params) { foundDrawing(dev); };
		device.stroke_path		= [](fz_context *, fz_device *dev, const fz_path *, const fz_stroke_state *, fz_matrix, fz_colorspace *, const float *, float, fz_color_params) { foundDrawing(dev); };
		device.fill_text		= [](fz_context *, fz_device *dev, const fz_text *, fz_matrix, fz_colorspace *, const float *, float, fz_color_params) { foundDrawing(dev); };
		device.stroke_text		= [](fz_context *, fz_device *dev, const fz_text *, const fz_stroke_state *, fz_matrix, fz_colorspace *, const float *, float, fz_color_params) { foundDrawing(dev); };
		device.fill_shade		= [](fz_context *, fz_device *dev, fz_shade *, fz_matrix, float, fz_color_params) { foundDrawing(dev); };
		device.fill_image		= [](fz_context *, fz_device *dev, fz_image *image, fz_matrix place, float, fz_color_params) { foundImage(dev, image, place); };
		device.fill_image_mask	= [](fz_context *, fz_device *dev, fz_image *image, fz_matrix place, fz_colorspace *, const float *, float, fz_color_params) { foundImage(dev, image, place); };
		fz_run_page(ctx, page, &device, fz_identity, &cookie);
		fz_close_device(ctx, &device);
		if(!finder->drawn) result = finder->density;
	}
	fz_always(ctx) {
		fz_drop_device(ctx, reinterpret_cast<fz_device *>(finder));
	}
	fz_catch(ctx) {
		fz_ignore_error(ctx);		// it will come again when the page is drawn
		result = 0.0f;
	}
	return result;
}

static void render(fz_context *ctx, const QByteArray &data, int maxSide, Page &page)
{
	fz_stream	*stream	  = nullptr;
	fz_document *document = nullptr;
	fz_page		*first	  = nullptr;
	fz_device	*device	  = nullptr;

	fz_var(stream);
	fz_var(document);
	fz_var(first);
	fz_var(device);
	fz_try(ctx) {
		fz_register_document_handlers(ctx);
		stream	 = fz_open_memory(ctx, reinterpret_cast<const unsigned char *>(data.constData()), static_cast<size_t>(data.size()));
		document = fz_open_document_with_stream(ctx, "application/pdf", stream);
		page.locked = (fz_needs_password(ctx, document) != 0);
		if(!page.locked) {
			page.count = fz_count_pages(ctx, document);
			fz_lookup_metadata(ctx, document, FZ_META_INFO_TITLE, page.title, sizeof(page.title));
			fz_lookup_metadata(ctx, document, FZ_META_INFO_AUTHOR, page.author, sizeof(page.author));

			first = fz_load_page(ctx, document, 0);
			const fz_rect box = fz_bound_page(ctx, first);
			page.width	= box.x1 - box.x0;
			page.height = box.y1 - box.y0;
			if(!(page.width > 0.0f) || !(page.height > 0.0f)) fz_throw(ctx, FZ_ERROR_FORMAT, "empty page");

			// a small picture stays small
			const float		most   = largestScale(ctx, first), fitted = static_cast<float>(maxSide) / fz_max(page.width, page.height);
			const float		scale  = (most > 0.0f) ? fz_min(fitted, most) : fitted;
			const fz_matrix matrix = fz_pre_translate(fz_scale(scale, scale), -box.x0, -box.y0);
			const fz_irect	pixels = fz_make_irect(0, 0, fz_clampi(static_cast<int>(page.width * scale + 0.5f), 1, maxSide), fz_clampi(static_cast<int>(page.height * scale + 0.5f), 1, maxSide));
			page.pixmap = fz_new_pixmap_with_bbox(ctx, fz_device_rgb(ctx), pixels, nullptr, 0);
			fz_clear_pixmap_with_value(ctx, page.pixmap, 255);
			device = fz_new_draw_device(ctx, matrix, page.pixmap);
			fz_run_page(ctx, first, device, fz_identity, nullptr);
			fz_close_device(ctx, device);
		}
	}
	fz_always(ctx) {
		fz_drop_device(ctx, device);
		fz_drop_page(ctx, first);
		fz_drop_document(ctx, document);
		fz_drop_stream(ctx, stream);
	}
	fz_catch(ctx) {
		fz_strlcpy(page.error, fz_caught_message(ctx), sizeof(page.error));
		fz_drop_pixmap(ctx, page.pixmap);
		page.pixmap = nullptr;
	}
}

static void renderFont(fz_context *ctx, const QByteArray &data, int maxSide, int smallSide, Page &page)
{
	fz_try(ctx) {
		page.pixmap = FontSheet::draw(ctx, data, maxSide, false);
		page.small	= FontSheet::draw(ctx, data, smallSide, true);
	}
	fz_catch(ctx) {
		fz_strlcpy(page.error, fz_caught_message(ctx), sizeof(page.error));
	}
}

static QImage taken(fz_context *ctx, fz_pixmap *&pixmap)
{
	if(pixmap == nullptr) return QImage();

	const QImage image = QImage(fz_pixmap_samples(ctx, pixmap), fz_pixmap_width(ctx, pixmap), fz_pixmap_height(ctx, pixmap), fz_pixmap_stride(ctx, pixmap), QImage::Format_RGB888).copy();
	fz_drop_pixmap(ctx, pixmap);
	pixmap = nullptr;
	return image;
}

static QList<QImage> work(Kind kind, const QByteArray &data, int maxSide, int smallSide, Page &page)
{
	QList<QImage> images;
	size_t			 used	= 0;
	fz_alloc_context memory = {&used, allocate, reallocate, release};
	fz_context		*ctx	= fz_new_context(&memory, nullptr, FZ_STORE_DEFAULT);

	if(ctx == nullptr) return images;
	fz_set_warning_callback(ctx, quiet, nullptr);
	fz_set_error_callback(ctx, quiet, nullptr);

	if(kind == Font) renderFont(ctx, data, maxSide, smallSide, page);
	else			 render(ctx, data, maxSide, page);
	images << taken(ctx, page.pixmap);
	if(kind == Font) images << taken(ctx, page.small);
	fz_drop_context(ctx);

	return images;
}

namespace
{
	// A helper whose program has crashed would go on and block its file
	class ParentWatch
	{
		public:
			ParentWatch()
			{
#ifdef Q_OS_WIN
				const HANDLE	snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
				PROCESSENTRY32W entry	 = {};
				entry.dwSize = sizeof(entry);
				if(snapshot == INVALID_HANDLE_VALUE) return;
				for(BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
					if(entry.th32ProcessID != GetCurrentProcessId()) continue;
					mParent = OpenProcess(SYNCHRONIZE, FALSE, entry.th32ParentProcessID);
					mGone	= (mParent == nullptr);
					break;
				}
				CloseHandle(snapshot);
#else
				mParent = getppid();
#endif
			}

#ifdef Q_OS_WIN
			~ParentWatch() { if(mParent != nullptr) CloseHandle(mParent); }
			bool isGone() const { return mGone || ((mParent != nullptr) && (WaitForSingleObject(mParent, 0) == WAIT_OBJECT_0)); }
#else
			bool isGone() const { return getppid() != mParent; }
#endif

		private:
#ifdef Q_OS_WIN
			HANDLE mParent = nullptr;
			bool   mGone   = false;
#else
			pid_t mParent;
#endif
			Q_DISABLE_COPY(ParentWatch)
	};
}

bool DocumentReader::isHelper(int argc, char *argv[])
{
	return (argc == 2) && (std::strcmp(argv[1], HelperArgument) == 0);
}

int DocumentReader::help()
{
#ifdef Q_OS_WIN
	_setmode(_fileno(stdin), _O_BINARY);
	_setmode(_fileno(stdout), _O_BINARY);
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);		// no window if it crashes
#endif

#ifndef Q_OS_WIN
	// libarchive gives no name at all to a file whose name does not fit into the character
	// set of the system, and before QApplication that is plain ASCII
	for(const char *name : {"C.UTF-8", "en_US.UTF-8", "UTF-8"}) if(std::setlocale(LC_CTYPE, name) != nullptr) break;
#endif

	// the file may be large: directly to its place, without a second copy
	qint32 kind = 0, maxSide = 0, smallSide = 0;
	qint64 size = 0;
	if((std::fread(&kind, sizeof(kind), 1, stdin) != 1) || (std::fread(&maxSide, sizeof(maxSide), 1, stdin) != 1) || (std::fread(&smallSide, sizeof(smallSide), 1, stdin) != 1) || (std::fread(&size, sizeof(size), 1, stdin) != 1)) return 1;
	if((maxSide < 1) || (smallSide < 1) || (size < 1)) return 1;
	QByteArray data(static_cast<qsizetype>(size), Qt::Uninitialized);
	if(std::fread(data.data(), 1, static_cast<size_t>(size), stdin) != static_cast<size_t>(size)) return 1;

	// nested PDF files need more stack than the main thread has on Windows
	Page				   page;
	QList<QImage>		   images;
	QMap<QString, QString> details;
	ComicReader::Unpacked  comic;
	const std::unique_ptr<QThread> thread(QThread::create([&] {
		if(kind == Comic) {
			comic		= ComicReader::unpackRar(data);
			page.count	= comic.pages;
			page.locked = comic.locked;
			return;
		}
		if(kind == Font) {
			const bool web = data.startsWith("wOFF");
			data	= FontSheet::unpacked(data);
			details = FontSheet::describe(data);
			if(web) details["format"] = "woff";
		}
		images = work(static_cast<Kind>(kind), data, maxSide, smallSide, page);
	}));
	thread->setStackSize(8 * 1024 * 1024);
	thread->start();
	const ParentWatch parent;
	QElapsedTimer	  timer;
	timer.start();
	while(!thread->wait(250)) {
		if(parent.isGone() || timer.hasExpired(HelperTimeout)) std::_Exit(1);
	}

	QByteArray	output;
	QDataStream stream(&output, QIODevice::WriteOnly);
	stream.setVersion(QDataStream::Qt_6_0);
	stream << Magic << qint32(page.count) << page.width << page.height << page.locked << QByteArray(page.title) << QByteArray(page.author) << ((kind == Comic) ? comic.error : QByteArray(page.error)) << details << comic.first << qint32(images.size());
	for(const QImage &image : std::as_const(images)) {
		stream << qint32(image.width()) << qint32(image.height());
		for(int y = 0; y < image.height(); y++) stream.writeRawData(reinterpret_cast<const char *>(image.constScanLine(y)), image.width() * 3);
	}

	return ((std::fwrite(output.constData(), 1, static_cast<size_t>(output.size()), stdout) == static_cast<size_t>(output.size())) && (std::fflush(stdout) == 0)) ? 0 : 1;
}

// What the helper has written; no images and an error if there are none
static QList<QImage> parse(const QByteArray &answer, Kind kind, MediaResult &result, QMap<QString, QString> &details, QByteArray &file)
{
	QDataStream stream(answer);
	quint32		magic = 0;
	qint32		count = 0, pictures = 0;
	float		pageWidth = 0.0f, pageHeight = 0.0f;
	bool		locked = false;
	QByteArray	title, author, error;
	const auto	damaged = [&result, kind](const QString &reason) {
		 result.error = (kind == Font) ? QCoreApplication::translate("MediaReader", "The font is damaged or of an unknown kind")
						: (kind == Comic) ? QCoreApplication::translate("MediaReader", "The comic is damaged or of a kind that cannot be read")
						: QCoreApplication::translate("MediaReader", "The PDF is damaged or too complex");
		 if(!reason.isEmpty()) result.error += " (" + reason + ")";
		 return QList<QImage>();
	};

	stream.setVersion(QDataStream::Qt_6_0);
	stream >> magic >> count >> pageWidth >> pageHeight >> locked >> title >> author >> error >> details >> file >> pictures;
	if((stream.status() != QDataStream::Ok) || (magic != Magic)) return damaged(QString());

	result.pages	  = count;
	result.pageWidth  = qRound(pageWidth * 25.4 / 72.0);
	result.pageHeight = qRound(pageHeight * 25.4 / 72.0);
	result.title	  = QString::fromUtf8(title).simplified();
	result.author	  = QString::fromUtf8(author).simplified();
	if(locked) {
		result.error = (kind == Comic) ? QCoreApplication::translate("MediaReader", "The comic is protected with a password") : QCoreApplication::translate("MediaReader", "The PDF is protected with a password");
		return {};
	}
	if((kind == Comic) && error.isEmpty() && (count == 0) && file.isEmpty()) {
		result.error = QCoreApplication::translate("MediaReader", "There are no pictures in the comic");
		return {};
	}
	if(!error.isEmpty() || (pictures != ((kind == Font) ? 2 : (kind == Comic) ? 0 : 1))) return damaged(QString::fromUtf8(error));

	QList<QImage> images;
	for(int i = 0; i < pictures; i++) {
		qint32 width = 0, height = 0;
		stream >> width >> height;
		if((stream.status() != QDataStream::Ok) || (width < 1) || (height < 1)) return damaged(QString());
		QImage image(width, height, QImage::Format_RGB888);
		if(image.isNull()) return damaged(QString());
		for(int y = 0; y < height; y++) {
			if(stream.readRawData(reinterpret_cast<char *>(image.scanLine(y)), width * 3) != width * 3) return damaged(QString());
		}
		images << image;
	}
	return images;
}

static QList<QImage> ask(Kind kind, const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop, QMap<QString, QString> &details, QByteArray &file)
{
	if(stop()) return {};

	QProcess helper;
	helper.setStandardErrorFile(QProcess::nullDevice());
	helper.start(QCoreApplication::applicationFilePath(), {HelperArgument});
	if(!helper.waitForStarted()) {
		result.error = helper.errorString();
		return {};
	}
	// in portions, or all of it would be in memory once more
	const qint32 head[]	 = {kind, settings.previewSize, settings.thumbSize};
	const qint64 size	 = data.size();
	helper.write(reinterpret_cast<const char *>(head), sizeof(head));
	helper.write(reinterpret_cast<const char *>(&size), sizeof(size));
	for(qint64 done = 0; (done < size) && (helper.state() == QProcess::Running) && !stop();) {
		if(helper.bytesToWrite() > PieceSize) {
			helper.waitForBytesWritten(100);
			continue;
		}
		const qint64 piece = helper.write(data.constData() + done, qMin(PieceSize, size - done));
		if(piece < 0) break;
		done += piece;
	}
	helper.closeWriteChannel();		// once everything is written

	while((helper.state() != QProcess::NotRunning) && !helper.waitForFinished(20)) {
		if(!stop()) continue;
		helper.kill();
		helper.waitForFinished();
		return {};
	}

	return parse(((helper.exitStatus() == QProcess::NormalExit) && (helper.exitCode() == 0)) ? helper.readAllStandardOutput() : QByteArray(), kind, result, details, file);
}

QImage DocumentReader::read(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop)
{
	QMap<QString, QString> none;
	QByteArray			   file;

	result.codec = "pdf";
	return ask(Document, data, result, settings, stop, none, file).value(0);
}

QByteArray DocumentReader::readComic(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop)
{
	QMap<QString, QString> none;
	QByteArray			   file;

	result.codec = "cbr";
	ask(Comic, data, result, settings, stop, none, file);
	return result.error.isEmpty() ? file : QByteArray();
}

void DocumentReader::readFont(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop)
{
	QMap<QString, QString> details;
	QByteArray			   file;
	const QList<QImage>	   images = ask(Font, data, result, settings, stop, details, file);

	result.codec = details.take("format");
	result.title = details.take("title");
	for(auto it = details.cbegin(); it != details.cend(); ++it) result.set(it.key(), it.value());
	if(images.size() != 2) return;
	result.previews << MediaReader::makePreview(images.at(1), MediaPreview::Thumb, settings.thumbSize, settings.quality) << MediaReader::makePreview(images.at(0), MediaPreview::Large, settings.previewSize, settings.quality);
	result.ok = true;
}
