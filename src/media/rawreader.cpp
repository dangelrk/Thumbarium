// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "rawreader.h"

#include "photometadata.h"

#include <libraw/libraw.h>

#include <QDateTime>
#include <QIODevice>
#include <QTransform>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

static int progress(void *data, enum LibRaw_progress, int, int)
{
	return (*static_cast<const StopFunction *>(data))() ? 1 : 0;		// 1 cancels
}

// The decoders of LibRaw only look at a flag of their own
class Canceller
{
	public:
		Canceller(LibRaw *raw, const StopFunction &stop)
			: mThread([this, raw, stop] {
				  std::unique_lock<std::mutex> lock(mMutex);
				  while(!mWake.wait_for(lock, std::chrono::milliseconds(50), [this] { return mDone; })) {
					  if(stop()) raw->setCancelFlag();
				  }
			  })
		{
		}
		~Canceller()
		{
			{
				const std::lock_guard<std::mutex> lock(mMutex);
				mDone = true;
			}
			mWake.notify_one();
			mThread.join();
		}

	private:
		std::mutex				mMutex;
		std::condition_variable mWake;
		bool					mDone = false;
		std::thread				mThread;		// last, it uses the others
};

// LibRaw reads through the file that is open already. With its own one nobody would
// notice that the drive failed, and it cannot be cancelled.
class RawStream final : public LibRaw_abstract_datastream
{
	public:
		RawStream(QIODevice *device, const StopFunction &stop) : mDevice(device), mStop(stop) {}

		int valid() override { return mDevice->isOpen() ? 1 : 0; }
		int read(void *data, size_t size, size_t count) override
		{
			const qint64 wanted = static_cast<qint64>(size * count);
			if((wanted <= 0) || mStop()) return 0;
			const qint64 done = qMax<qint64>(0, mDevice->read(static_cast<char *>(data), wanted));
			return static_cast<int>((done + static_cast<qint64>(size) - 1) / static_cast<qint64>(size));
		}
		// behind the end is the end, as LibRaw does it itself for data in memory
		int seek(INT64 offset, int from) override
		{
			const qint64 start = (from == SEEK_CUR) ? mDevice->pos() : (from == SEEK_END) ? mDevice->size() : 0;
			return mDevice->seek(qBound<qint64>(0, start + offset, mDevice->size())) ? 0 : -1;
		}
		INT64 tell() override { return mDevice->pos(); }
		INT64 size() override { return mDevice->size(); }
		int	  eof() override { return mDevice->atEnd() ? 1 : 0; }
		int	  get_char() override
		{
			char c = 0;
			return mDevice->getChar(&c) ? static_cast<uchar>(c) : -1;
		}
		char *gets(char *text, int size) override
		{
			if(size < 1) return nullptr;
			int	 length = 0;
			char c		= 0;
			while((length < size - 1) && mDevice->getChar(&c)) {
				text[length++] = c;
				if(c == '\n') break;
			}
			text[length] = 0;
			return (length > 0) ? text : nullptr;
		}
		int scanf_one(const char *format, void *value) override
		{
			const QByteArray part = mDevice->peek(24);
			const int		 res  = std::sscanf(part.constData(), format, value);
			// on to the end of the number
			char c = 0;
			for(int i = 0; (res > 0) && (i < 24) && mDevice->getChar(&c); i++) {
				const QByteArray next = mDevice->peek(1);
				if(next.isEmpty() || (next.at(0) == 0) || (next.at(0) == ' ') || (next.at(0) == '\t') || (next.at(0) == '\n')) break;
			}
			return res;
		}

	private:
		QIODevice		   *mDevice;
		const StopFunction &mStop;
};

// dcraw notation: 3 = 180 degrees, 5 = 90 counterclockwise, 6 = 90 clockwise
static QImage upright(const QImage &image, int flip)
{
	const int angle = (flip == 3) ? 180 : (flip == 5) ? 270 : (flip == 6) ? 90 : 0;

	return (angle == 0) ? image : image.transformed(QTransform().rotate(angle));
}

static QImage fromProcessed(const libraw_processed_image_t *picture, int side)
{
	if(picture == nullptr) return QImage();
	if(picture->type == LIBRAW_IMAGE_JPEG) return MediaReader::decode(QByteArray::fromRawData(reinterpret_cast<const char *>(picture->data), static_cast<qsizetype>(picture->data_size)), side);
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
	const QImage			  image	  = fromProcessed(picture, wanted * 2);
	LibRaw::dcraw_clear_mem(picture);

	// some cameras store it upright already
	const int flip = raw.imgdata.sizes.flip;
	if((flip >= 5) && (image.height() > image.width())) return image;

	return upright(image, flip);
}

// LibRaw is too large for the stack of a thread
static std::unique_ptr<LibRaw> newRaw(const StopFunction &stop)
{
	std::unique_ptr<LibRaw> raw(new LibRaw);

	raw->set_progress_handler(progress, const_cast<StopFunction *>(&stop));
	raw->set_dataerror_handler([](void *, const char *, INT64) {}, nullptr);		// not to the console
	raw->imgdata.rawparams.max_raw_memory_mb = 1024;

	return raw;
}

static std::optional<double> coordinate(const float (&parts)[3], bool negative, double limit)
{
	const double value = parts[0] + parts[1] / 60.0 + parts[2] / 3600.0;
	if(!std::isfinite(value) || (value < 0.0) || (value > limit)) return std::nullopt;

	return negative ? -value : value;
}

static void describe(const LibRaw &raw, MediaResult &result)
{
	const libraw_image_sizes_t &sizes = raw.imgdata.sizes;

	result.width  = sizes.width;
	result.height = sizes.height;
	if(sizes.flip & 4) qSwap(result.width, result.height);
	result.codec = "RAW";
	// LibRaw knows some cameras whose file format hides the name from Exiv2
	result.camera = QString("%1 %2").arg(QString::fromLatin1(raw.imgdata.idata.make), QString::fromLatin1(raw.imgdata.idata.model)).simplified();

	// Usually PhotoMetadata replaces these, but it does not find them everywhere.
	// LibRaw turned the time of the camera into UTC as if it were local.
	const qint64 time = raw.imgdata.other.timestamp;
	if(time > 0) result.taken = QDateTime::fromSecsSinceEpoch(time).toString("yyyy-MM-ddTHH:mm:ss");

	const libraw_imgother_t &other = raw.imgdata.other;
	result.set("lens", QString::fromLatin1(raw.imgdata.lens.Lens).simplified());
	result.set("aperture", PhotoMetadata::aperture(other.aperture));
	result.set("exposure", PhotoMetadata::exposure(other.shutter));
	if(other.iso_speed >= 1.0f) result.set("iso", QString::number(qRound(other.iso_speed)));
	result.set("focal", PhotoMetadata::focal(other.focal_len));
	result.set("photographer", QString::fromUtf8(other.artist).simplified());

	const libraw_gps_info_t &gps = raw.imgdata.other.parsed_gps;
	if(gps.gpsparsed) {
		const auto latitude	 = coordinate(gps.latitude, gps.latref == 'S', 90.0);
		const auto longitude = coordinate(gps.longitude, gps.longref == 'W', 180.0);
		if(latitude && longitude && ((*latitude != 0.0) || (*longitude != 0.0))) {
			result.latitude	 = latitude;
			result.longitude = longitude;
		}
	}
}

QImage RawReader::readEmbedded(QIODevice *device, MediaResult &result, const MediaSettings &settings, const StopFunction &stop)
{
	RawStream					  stream(device, stop);		// must live longer than LibRaw
	const std::unique_ptr<LibRaw> raw = newRaw(stop);
	const Canceller				  canceller(raw.get(), stop);

	const int error = raw->open_datastream(&stream);
	if(error != LIBRAW_SUCCESS) return QImage();

	const QImage preview = embedded(*raw, settings.previewSize);
	if(qMax(preview.width(), preview.height()) < settings.previewSize) return QImage();
	describe(*raw, result);

	return preview;
}

QImage RawReader::read(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop)
{
	const std::unique_ptr<LibRaw> raw = newRaw(stop);
	const Canceller				  canceller(raw.get(), stop);

	int error = raw->open_buffer(data.constData(), static_cast<size_t>(data.size()));
	if(error != LIBRAW_SUCCESS) {
		result.error = QString::fromUtf8(libraw_strerror(error));
		return QImage();
	}

	const libraw_image_sizes_t &sizes = raw->imgdata.sizes;
	describe(*raw, result);

	const QImage preview = embedded(*raw, settings.previewSize);
	if((qMax(preview.width(), preview.height()) >= settings.previewSize) || stop()) return preview;

	// even strongly compressed, a pixel needs more than half a bit; otherwise a
	// damaged header makes a small file ask for gigabytes
	if(static_cast<qint64>(sizes.raw_width) * sizes.raw_height > data.size() * 16LL) {
		if(preview.isNull()) result.error = QString::fromUtf8(libraw_strerror(LIBRAW_IO_ERROR));
		return preview;
	}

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
	const QImage			  image	  = fromProcessed(picture, 0);
	LibRaw::dcraw_clear_mem(picture);

	return image.isNull() ? preview : image;
}
