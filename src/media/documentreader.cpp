// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "documentreader.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QProcess>
#include <QThread>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <fcntl.h>
#include <io.h>
#endif

extern "C" {
#include <mupdf/fitz.h>
}

static const char	  HelperArgument[] = "--thumbarium-read-document";
static const quint32  Magic			   = 0x54686450;
static const size_t	  MemoryLimit	   = size_t(1) << 30;		// for MuPDF, on top of the file itself
static const int	  HelperTimeout	   = 5 * 60 * 1000;		// if the program that waits for it is gone

namespace
{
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

			const float		scale  = static_cast<float>(maxSide) / fz_max(page.width, page.height);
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

static QImage work(const QByteArray &data, int maxSide, Page &page)
{
	QImage		image;
	size_t			 used	= 0;
	fz_alloc_context memory = {&used, allocate, reallocate, release};
	fz_context		*ctx	= fz_new_context(&memory, nullptr, FZ_STORE_DEFAULT);

	if(ctx == nullptr) return image;
	fz_set_warning_callback(ctx, quiet, nullptr);
	fz_set_error_callback(ctx, quiet, nullptr);

	render(ctx, data, maxSide, page);
	if(page.pixmap != nullptr) {
		image = QImage(fz_pixmap_samples(ctx, page.pixmap), fz_pixmap_width(ctx, page.pixmap), fz_pixmap_height(ctx, page.pixmap), fz_pixmap_stride(ctx, page.pixmap), QImage::Format_RGB888).copy();
		fz_drop_pixmap(ctx, page.pixmap);
		page.pixmap = nullptr;
	}
	fz_drop_context(ctx);

	return image;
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

	// a pipe gives a file in many small pieces, fread() waits for all of them
	QByteArray input, data;
	qint32	   maxSide = 0;
	char	   piece[65536];
	for(size_t size; (size = std::fread(piece, 1, sizeof(piece), stdin)) > 0;) input.append(piece, static_cast<qsizetype>(size));
	{
		QDataStream stream(input);
		stream.setVersion(QDataStream::Qt_6_0);
		stream >> maxSide >> data;
		if((stream.status() != QDataStream::Ok) || (maxSide < 1)) return 1;
	}
	input = QByteArray();

	// nested PDF files need more stack than the main thread has on Windows
	Page   page;
	QImage image;
	const std::unique_ptr<QThread> thread(QThread::create([&] { image = work(data, maxSide, page); }));
	thread->setStackSize(8 * 1024 * 1024);
	thread->start();
	if(!thread->wait(HelperTimeout)) std::_Exit(1);

	QByteArray	output;
	QDataStream stream(&output, QIODevice::WriteOnly);
	stream.setVersion(QDataStream::Qt_6_0);
	stream << Magic << qint32(page.count) << page.width << page.height << page.locked << QByteArray(page.title) << QByteArray(page.author) << QByteArray(page.error)
		   << qint32(image.width()) << qint32(image.height());
	for(int y = 0; y < image.height(); y++) stream.writeRawData(reinterpret_cast<const char *>(image.constScanLine(y)), image.width() * 3);

	return ((std::fwrite(output.constData(), 1, static_cast<size_t>(output.size()), stdout) == static_cast<size_t>(output.size())) && (std::fflush(stdout) == 0)) ? 0 : 1;
}

// What the helper has written; null image and an error if there is none
static QImage parse(const QByteArray &answer, MediaResult &result)
{
	QDataStream stream(answer);
	quint32		magic = 0;
	qint32		count = 0, width = 0, height = 0;
	float		pageWidth = 0.0f, pageHeight = 0.0f;
	bool		locked = false;
	QByteArray	title, author, error;
	const auto	damaged = [&result](const QString &reason) {
		 result.error = QCoreApplication::translate("MediaReader", "The PDF is damaged or too complex");
		 if(!reason.isEmpty()) result.error += " (" + reason + ")";
		 return QImage();
	};

	stream.setVersion(QDataStream::Qt_6_0);
	stream >> magic >> count >> pageWidth >> pageHeight >> locked >> title >> author >> error >> width >> height;
	if((stream.status() != QDataStream::Ok) || (magic != Magic)) return damaged(QString());

	result.pages	  = count;
	result.pageWidth  = qRound(pageWidth * 25.4 / 72.0);
	result.pageHeight = qRound(pageHeight * 25.4 / 72.0);
	result.title	  = QString::fromUtf8(title).simplified();
	result.author	  = QString::fromUtf8(author).simplified();
	if(locked) {
		result.error = QCoreApplication::translate("MediaReader", "The PDF is protected with a password");
		return QImage();
	}
	if(!error.isEmpty() || (width < 1) || (height < 1)) return damaged(QString::fromUtf8(error));

	QImage image(width, height, QImage::Format_RGB888);
	if(image.isNull()) return damaged(QString());
	for(int y = 0; y < height; y++) {
		if(stream.readRawData(reinterpret_cast<char *>(image.scanLine(y)), width * 3) != width * 3) return damaged(QString());
	}
	return image;
}

QImage DocumentReader::read(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop)
{
	if(stop()) return QImage();
	result.codec = "pdf";

	QProcess helper;
	helper.setStandardErrorFile(QProcess::nullDevice());
	helper.start(QCoreApplication::applicationFilePath(), {HelperArgument});
	if(!helper.waitForStarted()) {
		result.error = helper.errorString();
		return QImage();
	}
	{
		QDataStream stream(&helper);
		stream.setVersion(QDataStream::Qt_6_0);
		stream << qint32(settings.documentSize) << data;
	}
	helper.closeWriteChannel();		// once everything is written

	while((helper.state() != QProcess::NotRunning) && !helper.waitForFinished(20)) {
		if(!stop()) continue;
		helper.kill();
		helper.waitForFinished();
		return QImage();
	}

	return parse(((helper.exitStatus() == QProcess::NormalExit) && (helper.exitCode() == 0)) ? helper.readAllStandardOutput() : QByteArray(), result);
}
