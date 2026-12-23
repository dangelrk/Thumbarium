// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "documentreader.h"

#include <QCoreApplication>
#include <QThread>

#include <memory>

extern "C" {
#include <mupdf/fitz.h>
}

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

static void quiet(void *, const char *)
{
}

static void render(fz_context *ctx, const QByteArray &data, int maxSide, fz_cookie *cookie, Page &page)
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
			fz_run_page(ctx, first, device, fz_identity, cookie);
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

static QImage work(const QByteArray &data, int maxSide, fz_cookie *cookie, Page &page)
{
	QImage		image;
	fz_context *ctx = fz_new_context(nullptr, nullptr, FZ_STORE_DEFAULT);

	if(ctx == nullptr) return image;
	fz_set_warning_callback(ctx, quiet, nullptr);
	fz_set_error_callback(ctx, quiet, nullptr);

	render(ctx, data, maxSide, cookie, page);
	if(page.pixmap != nullptr) {
		image = QImage(fz_pixmap_samples(ctx, page.pixmap), fz_pixmap_width(ctx, page.pixmap), fz_pixmap_height(ctx, page.pixmap), fz_pixmap_stride(ctx, page.pixmap), QImage::Format_RGB888).copy();
		fz_drop_pixmap(ctx, page.pixmap);
		page.pixmap = nullptr;
	}
	fz_drop_context(ctx);

	return image;
}

QImage DocumentReader::read(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop)
{
	Page	  page;
	QImage	  image;
	fz_cookie cookie = {};

	if(stop()) return image;

	// In its own thread: nested PDF files need more stack than the threads of a
	// pool have on macOS, and drawing has to be stopped from outside
	const std::unique_ptr<QThread> thread(QThread::create([&] { image = work(data, settings.documentSize, &cookie, page); }));
	thread->setStackSize(8 * 1024 * 1024);
	thread->start();
	while(!thread->wait(20)) {
		if(stop()) cookie.abort = 1;
	}

	result.codec	  = "pdf";
	result.pages	  = page.count;
	result.pageWidth  = qRound(page.width * 25.4 / 72.0);
	result.pageHeight = qRound(page.height * 25.4 / 72.0);
	result.title	  = QString::fromUtf8(page.title).simplified();
	result.author	  = QString::fromUtf8(page.author).simplified();
	if(page.locked)			   result.error = QCoreApplication::translate("MediaReader", "The PDF is protected with a password");
	else if(page.error[0] != 0) result.error = QString::fromUtf8(page.error);

	return (cookie.abort != 0) ? QImage() : image;		// not half a page
}
