// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "rawreader.h"

#include <libraw/libraw.h>

#include <QTransform>

#include <memory>

static int progress(void *data, enum LibRaw_progress, int, int)
{
	return (*static_cast<const StopFunction *>(data))() ? 1 : 0;		// 1 cancels
}

// dcraw notation: 3 = 180 degrees, 5 = 90 counterclockwise, 6 = 90 clockwise
static QImage upright(const QImage &image, int flip)
{
	const int angle = (flip == 3) ? 180 : (flip == 5) ? 270 : (flip == 6) ? 90 : 0;

	return (angle == 0) ? image : image.transformed(QTransform().rotate(angle));
}

static QImage fromProcessed(const libraw_processed_image_t *picture)
{
	if(picture == nullptr) return QImage();
	if(picture->type == LIBRAW_IMAGE_JPEG) return QImage::fromData(picture->data, static_cast<int>(picture->data_size));
	if((picture->type != LIBRAW_IMAGE_BITMAP) || (picture->bits != 8)) return QImage();

	const int  colors = picture->colors;
	const bool gray	  = (colors == 1);
	if(!gray && (colors != 3)) return QImage();
	if(picture->data_size < static_cast<unsigned int>(picture->width) * picture->height * colors) return QImage();

	return QImage(picture->data, picture->width, picture->height, picture->width * colors, gray ? QImage::Format_Grayscale8 : QImage::Format_RGB888).copy();
}

static QImage embedded(LibRaw &raw, int wanted)
{
	const libraw_thumbnail_list_t &list = raw.imgdata.thumbs_list;

	// The smallest one that is large enough, or else the largest
	int best = -1, bestSide = 0;
	for(int i = 0; i < qMin<int>(list.thumbcount, LIBRAW_THUMBNAIL_MAXCOUNT); i++) {
		const int  side	  = qMax<int>(list.thumblist[i].twidth, list.thumblist[i].theight);
		const bool better = (bestSide < wanted) ? (side > bestSide) : ((side >= wanted) && (side < bestSide));
		if((best < 0) || better) {
			best	 = i;
			bestSide = side;
		}
	}
	if((best >= 0) ? (raw.unpack_thumb_ex(best) != LIBRAW_SUCCESS) : (raw.unpack_thumb() != LIBRAW_SUCCESS)) return QImage();

	int						  error	  = 0;
	libraw_processed_image_t *picture = raw.dcraw_make_mem_thumb(&error);
	const QImage			  image	  = fromProcessed(picture);
	LibRaw::dcraw_clear_mem(picture);

	// some cameras store it upright already
	const int flip = raw.imgdata.sizes.flip;
	if((flip >= 5) && (image.height() > image.width())) return image;

	return upright(image, flip);
}

QImage RawReader::read(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop)
{
	// LibRaw is too large for the stack of a thread
	const std::unique_ptr<LibRaw> raw(new LibRaw);

	raw->set_progress_handler(progress, const_cast<StopFunction *>(&stop));

	int error = raw->open_buffer(data.constData(), static_cast<size_t>(data.size()));
	if(error != LIBRAW_SUCCESS) {
		result.error = QString::fromUtf8(libraw_strerror(error));
		return QImage();
	}

	const libraw_image_sizes_t &sizes = raw->imgdata.sizes;
	result.width  = sizes.width;
	result.height = sizes.height;
	if(sizes.flip & 4) qSwap(result.width, result.height);
	result.codec = "RAW";
	// LibRaw knows some cameras whose file format hides the name from Exiv2
	result.camera = QString("%1 %2").arg(QString::fromLatin1(raw->imgdata.idata.make), QString::fromLatin1(raw->imgdata.idata.model)).simplified();

	const QImage preview = embedded(*raw, settings.previewSize);
	if((qMax(preview.width(), preview.height()) >= settings.previewSize) || stop()) return preview;

	// only a small one inside: develop at half size, good enough for a preview
	raw->imgdata.params.half_size	  = 1;
	raw->imgdata.params.use_camera_wb = 1;
	raw->imgdata.params.output_bps	  = 8;
	error = raw->unpack();
	if(error == LIBRAW_SUCCESS) error = raw->dcraw_process();
	if(error != LIBRAW_SUCCESS) {
		if(preview.isNull()) result.error = QString::fromUtf8(libraw_strerror(error));
		return preview;
	}

	libraw_processed_image_t *picture = raw->dcraw_make_mem_image(&error);	// upright
	const QImage			  image	  = fromProcessed(picture);
	LibRaw::dcraw_clear_mem(picture);

	return image.isNull() ? preview : image;
}
