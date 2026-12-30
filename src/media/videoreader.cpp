// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "videoreader.h"

#include <QBuffer>
#include <QColorSpace>
#include <QElapsedTimer>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QSet>
#include <QtEndian>
#include <QCoreApplication>
#include <QIODevice>
#include <QRegularExpression>
#include <QStringList>
#include <QTransform>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

namespace {

QString errorText(int code)
{
	char text[AV_ERROR_MAX_STRING_SIZE] = "";
	av_strerror(code, text, sizeof(text));
	return QString::fromUtf8(text);
}

struct Source {
	QIODevice	 *device;
	StopFunction  stop;
	int			  errors = 0;
	qint64		  bytes	 = 0;		// read so far
	qint64		  most	 = -1;		// give up behind so many, -1: never
	QElapsedTimer since;			// if valid, give up after SlowSearch
	bool		  tooSlow = false;	// has given up
};

// Without an index there is no way to jump: everything up to the wanted place is read. For
// a large film that would take minutes for each picture, even longer on a slow drive.
const qint64 MostSearched = 32 * 1024 * 1024;			// so much for one jump tells that it is like that
const qint64 LargeFilm	  = 4LL * 1024 * 1024 * 1024;	// smaller ones are read, as long as it is fast enough
const int	 SlowSearch	  = 100 * 1000;		// for one jump, less than anybody waits for a picture
const qint64 MostAtStart  = 100 * 1024 * 1024;			// for the pictures from the beginning instead

int readSource(void *opaque, uint8_t *buffer, int size)
{
	Source *source = static_cast<Source *>(opaque);

	if(source->stop()) return AVERROR_EXIT;
	source->tooSlow = source->tooSlow || ((source->most >= 0) && (source->bytes >= source->most)) || (source->since.isValid() && source->since.hasExpired(SlowSearch));
	if(source->tooSlow) return AVERROR_EXIT;

	const qint64 position = source->device->pos();
	const qint64 count	  = source->device->read(reinterpret_cast<char *>(buffer), size);

	if(count < 0) {
		// A scratch: go on behind it, the decoder copes with a gap. Not for
		// ever, every attempt may take the drive many seconds.
		const qint64 gap = qMin<qint64>(size, source->device->size() - position);
		if((gap <= 0) || (++source->errors > 32) || !source->device->seek(position + gap)) return AVERROR(EIO);
		std::memset(buffer, 0, static_cast<size_t>(gap));
		return static_cast<int>(gap);
	}
	if(count == 0) return AVERROR_EOF;
	source->bytes += count;

	return static_cast<int>(count);
}

int64_t seekSource(void *opaque, int64_t offset, int whence)
{
	QIODevice *device = static_cast<Source *>(opaque)->device;

	if(whence & AVSEEK_SIZE) return device->size();

	switch(whence & ~AVSEEK_FORCE) {
		case SEEK_CUR: offset += device->pos();	 break;
		case SEEK_END: offset += device->size(); break;
		default:								 break;
	}
	if((offset < 0) || !device->seek(offset)) return AVERROR(EIO);

	return offset;
}

int interrupted(void *opaque)
{
	return static_cast<Source *>(opaque)->stop() ? 1 : 0;
}

// The turn or reflection that brings a picture upright, from the display matrix
// of the file; only multiples of 90 degrees
QTransform uprightTransform(const AVPacketSideData *data)
{
	if((data == nullptr) || (data->size < 9 * sizeof(int32_t))) return QTransform();

	const int32_t *m	= reinterpret_cast<const int32_t *>(data->data);
	const auto	   sign = [](int32_t value) { return (value < 0) ? -1.0 : 1.0; };
	const auto	   size = [](int32_t value) { return std::abs(static_cast<double>(value)); };

	if((size(m[0]) + size(m[4]) == 0.0) && (size(m[1]) + size(m[3]) == 0.0)) return QTransform();
	if(size(m[0]) + size(m[4]) >= size(m[1]) + size(m[3])) return QTransform(sign(m[0]), 0.0, 0.0, sign(m[4]), 0.0, 0.0);
	return QTransform(0.0, sign(m[1]), sign(m[3]), 0.0, 0.0, 0.0);
}

void setColorProfile(QImage &image, const AVPacketSideData *data)
{
	if((data != nullptr) && !image.isNull()) image.setColorSpace(QColorSpace::fromIccProfile(QByteArray(reinterpret_cast<const char *>(data->data), static_cast<int>(data->size))));
}

// no photo or film is larger, but a damaged header may claim it
const int64_t MaxPixels	  = 400000000;
const int64_t LargePixels = 64000000;		// see ReadOptions::large

// An opened file with its best video stream and decoder
class Film
{
	public:
		Film(QIODevice *device, const StopFunction &stop) { mSource.device = device; mSource.stop = stop; }
		~Film()
		{
			sws_freeContext(mScaler);
			av_frame_free(&mFrame);
			av_packet_free(&mPacket);
			avcodec_free_context(&mCodec);
			avformat_close_input(&mFormat);
			if(mIO != nullptr) av_freep(&mIO->buffer);
			avio_context_free(&mIO);
		}

		// Jumping may not take for ever, see MostSearched. Once it did, there are no more pictures.
		void setHasty() { mHasty = true; }
		void setMost(qint64 bytes) { mSource.most = bytes; }
		bool isTooSlow() const { return mSource.tooSlow; }

		Film(const Film &) = delete;
		Film &operator=(const Film &) = delete;

		// a photo file may hold several pictures, then the main one is wanted
		bool open(bool photo);
		// only the container; the name helps where the content is ambiguous
		bool openFormat(int bufferSize, qint64 probe = 0, const QByteArray &name = QByteArray());

		QString			 error() const { return mError; }
		AVFormatContext *format() const { return mFormat; }
		AVStream		*stream() const { return mStream; }
		AVCodecContext	*codec() const { return mCodec; }

		QSize  displaySize() const;
		bool   isIff() const { return qstrcmp(mFormat->iformat->name, "iff") == 0; }		// from an Amiga

		// When each picture begins, without decoding anything; "duration" of all
		QList<qint64> pictureTimes(qint64 &duration);
		QTransform upright() const;
		int64_t	   timestamp() const { return mTimestamp; }		// of the last frame
		qint64	   timeMs(qint64 asked) const;		// the same as time, or "asked" if it has none
		qint64 durationMs() const;

		// "exact" decodes up to the given time, otherwise the key frame before it
		QImage frameAt(qint64 ms, bool exact, int maxSide);
		QImage nextFrame(int64_t target, int maxSide);
		QImage firstFrame(int maxSide);
		QImage photo();
		QImage single(AVCodecID id, const QByteArray &data);

		// HEIC photos consist of many tiles, each in a stream of its own
		const AVStreamGroup *tileGrid() const;
		QImage				 readTiles(const AVStreamGroup *group);

	private:
		Source			 mSource;
		bool			 mHasty	 = false;
		AVIOContext		*mIO	 = nullptr;
		AVFormatContext *mFormat = nullptr;
		AVStream		*mStream = nullptr;
		AVCodecContext	*mCodec	 = nullptr;
		AVPacket		*mPacket = nullptr;
		AVFrame			*mFrame	 = nullptr;
		SwsContext		*mScaler = nullptr;
		QString			 mError;
		int64_t			 mTimestamp	 = AV_NOPTS_VALUE;
		bool			 mSkipped	 = false;			// pictures were left out, later ones may need them
		bool			 mNeedKey	 = false;			// nothing decodes before the next key frame
		int64_t			 mLatestKey	 = INT64_MAX;		// ... which must not come later than this
		bool			 mKeyTooLate = false;

		const AVPacketSideData *sideData(AVPacketSideDataType type) const;

		bool   fail(const QString &text) { mError = text; return false; }
		QImage convert(int maxSide);
		QImage toRgb(const AVFrame *frame, const QSize &size);
		int	   seek(int64_t time);
};

bool Film::openFormat(int bufferSize, qint64 probe, const QByteArray &name)
{
	uint8_t *buffer = static_cast<uint8_t *>(av_malloc(bufferSize));

	mIO = avio_alloc_context(buffer, bufferSize, 0, &mSource, readSource, nullptr, seekSource);
	if(mIO == nullptr) {
		av_free(buffer);
		return fail(QCoreApplication::translate("MediaReader", "Out of memory"));
	}

	mFormat = avformat_alloc_context();
	if(mFormat == nullptr) return fail(QCoreApplication::translate("MediaReader", "Out of memory"));
	mFormat->pb = mIO;
	mFormat->flags |= AVFMT_FLAG_CUSTOM_IO;
	mFormat->interrupt_callback.callback = interrupted;
	mFormat->interrupt_callback.opaque	 = &mSource;
	if(probe > 0) {
		mFormat->probesize			  = probe;
		mFormat->max_analyze_duration = AV_TIME_BASE;
	}

	int res = avformat_open_input(&mFormat, name.isEmpty() ? nullptr : name.constData(), nullptr, nullptr);
	if(res < 0) return fail(errorText(res));

	res = avformat_find_stream_info(mFormat, nullptr);
	return (res >= 0) || fail(errorText(res));
}

bool Film::open(bool photo)
{
	if(!openFormat(256 * 1024)) return false;

	const AVCodec *decoder = nullptr;
	int			   wanted  = -1;
	for(unsigned int i = 0; photo && (i < mFormat->nb_streams); i++) {
		if(mFormat->streams[i]->disposition & AV_DISPOSITION_DEFAULT) wanted = static_cast<int>(i);
	}
	const int index = av_find_best_stream(mFormat, AVMEDIA_TYPE_VIDEO, wanted, -1, &decoder, 0);
	if((index < 0) || (decoder == nullptr)) return fail(QCoreApplication::translate("MediaReader", "No readable video stream"));

	mStream = mFormat->streams[index];
	for(unsigned int i = 0; i < mFormat->nb_streams; i++) {
		if(static_cast<int>(i) != index) mFormat->streams[i]->discard = AVDISCARD_ALL;
	}

	mCodec = avcodec_alloc_context3(decoder);
	if((mCodec == nullptr) || (avcodec_parameters_to_context(mCodec, mStream->codecpar) < 0)) return fail(QCoreApplication::translate("MediaReader", "Out of memory"));
	mCodec->max_pixels	 = MaxPixels;
	mCodec->pkt_timebase = mStream->time_base;
	mCodec->thread_count = 2;		// several films are read at the same time

	const int res = avcodec_open2(mCodec, decoder, nullptr);
	if(res < 0) return fail(errorText(res));

	mPacket = av_packet_alloc();
	mFrame	= av_frame_alloc();
	if((mPacket == nullptr) || (mFrame == nullptr)) return fail(QCoreApplication::translate("MediaReader", "Out of memory"));

	return true;
}

QSize Film::displaySize() const
{
	const auto fits = [](double width, double height) { return width * height <= static_cast<double>(MaxPixels); };
	int				 width	= mStream->codecpar->width;
	int				 height = mStream->codecpar->height;
	const AVRational sar	= av_guess_sample_aspect_ratio(mFormat, mStream, nullptr);

	// pixels ten times as wide as high are a damaged header
	if((sar.num > 0) && (sar.den > 0) && (av_q2d(sar) < 10.0) && (av_q2d(sar) > 0.1)) {
		const double shape = av_q2d(sar);
		// few lines as on the screen of an Amiga: better to enlarge them than to lose columns
		if(isIff() && (shape < 1.0)) {
			if(fits(width, height / shape)) height = static_cast<int>(std::lround(height / shape));
		} else if(fits(width * shape, height)) {
			width = static_cast<int>(std::lround(width * shape));
		}
	}

	return QSize(width, height);
}

const AVPacketSideData *Film::sideData(AVPacketSideDataType type) const
{
	return av_packet_side_data_get(mStream->codecpar->coded_side_data, mStream->codecpar->nb_coded_side_data, type);
}

QTransform Film::upright() const
{
	return uprightTransform(sideData(AV_PKT_DATA_DISPLAYMATRIX));
}

qint64 Film::durationMs() const
{
	if(mFormat->duration > 0) return mFormat->duration / (AV_TIME_BASE / 1000);
	if(mStream->duration > 0) return av_rescale_q(mStream->duration, mStream->time_base, AVRational{1, 1000});

	return 0;
}

// Rounded down: whoever asks for this time again gets the same picture, not the next
qint64 Film::timeMs(qint64 asked) const
{
	if(mTimestamp == AV_NOPTS_VALUE) return asked;

	const int64_t start = (mStream->start_time != AV_NOPTS_VALUE) ? mStream->start_time : 0;
	return qMax<qint64>(0, av_rescale_q_rnd(mTimestamp - start, mStream->time_base, AVRational{1, 1000}, AV_ROUND_DOWN));
}

int Film::seek(int64_t time)
{
	if(mHasty) {
		// Transport and program streams never have an index, but their times are found by
		// trying places. With a high bit rate that takes 100 MB, and still is fast.
		const bool tries = (qstrcmp(mFormat->iformat->name, "mpegts") == 0) || (qstrcmp(mFormat->iformat->name, "mpeg") == 0);
		if(!tries && (mSource.device->size() > LargeFilm)) mSource.most = mSource.bytes + MostSearched;
		else											   mSource.since.start();
	}
	const int res = av_seek_frame(mFormat, mStream->index, time, AVSEEK_FLAG_BACKWARD);
	if(mHasty) {
		mSource.most = -1;
		mSource.since.invalidate();
	}
	return mSource.tooSlow ? AVERROR_EXIT : res;
}

QImage Film::frameAt(qint64 ms, bool exact, int maxSide)
{
	const auto units  = [this](qint64 time) { return av_rescale_q(time, AVRational{1, 1000}, mStream->time_base); };
	int64_t	   target = units(ms);
	if(mStream->start_time != AV_NOPTS_VALUE) target += mStream->start_time;

	mCodec->skip_frame = exact ? AVDISCARD_DEFAULT : AVDISCARD_NONKEY;

	// Further on it goes faster than back to a key frame before the last picture
	if(exact && !mSkipped && (mTimestamp != AV_NOPTS_VALUE) && (target >= mTimestamp)) {
		const AVIndexEntry *key = avformat_index_get_entry_from_timestamp(mStream, target, AVSEEK_FLAG_BACKWARD);
		if((target - mTimestamp <= units(1000)) || ((key != nullptr) && (key->timestamp <= mTimestamp))) {
			if(target == mTimestamp) return QImage();
			const QImage image = nextFrame(target, maxSide);
			if(!image.isNull()) return image;
		}
	}

	// Some formats only find a time, not a key frame, and nothing before the
	// next key frame can be decoded. If that comes too late, start earlier.
	for(const qint64 earlier : {0, 2000, 10000, 60000, 300000, -1}) {
		const int64_t start = (earlier < 0) ? ((mStream->start_time != AV_NOPTS_VALUE) ? mStream->start_time : 0) : target - units(earlier);
		if(mSource.tooSlow) break;
		if(seek(start) < 0) {
			if(earlier < 0) break;
			continue;
		}
		avcodec_flush_buffers(mCodec);
		mSkipped	= !exact;
		mNeedKey	= true;
		mKeyTooLate = false;
		mLatestKey	= (exact && (earlier >= 0)) ? target : INT64_MAX;

		const QImage image = nextFrame(exact ? target : INT64_MIN, maxSide);
		if(!mKeyTooLate || mSource.stop()) return image;
	}

	return QImage();
}

QImage Film::nextFrame(int64_t target, int maxSide)
{
	bool draining = false;
	int	 dropped  = 0;
	int	 untimed  = 0;

	while(!mSource.stop()) {
		const int res = avcodec_receive_frame(mCodec, mFrame);

		if(res == 0) {
			// The first pictures after a jump may lack their time in recordings.
			// A few of them can be skipped, other films have no times at all.
			const bool noTime = (mFrame->best_effort_timestamp == AV_NOPTS_VALUE);
			if((target == INT64_MIN) || (noTime && (++untimed > 25)) || (!noTime && (mFrame->best_effort_timestamp >= target))) {
				mTimestamp = mFrame->best_effort_timestamp;
				return convert(maxSide);
			}
			continue;
		}
		if(res != AVERROR(EAGAIN)) break;		// end of file or error

		if(draining) break;
		if(av_read_frame(mFormat, mPacket) < 0) {
			// no key frame up to the end, there may be one before
			if(mNeedKey && (mLatestKey != INT64_MAX)) {
				mKeyTooLate = true;
				return QImage();
			}
			mNeedKey = false;
			avcodec_send_packet(mCodec, nullptr);
			draining = true;
			continue;
		}
		// damaged packets are skipped, the next one may be fine
		if(mPacket->stream_index == mStream->index) {
			// a few films do without marked key frames at all
			if(mNeedKey && ((mPacket->flags & AV_PKT_FLAG_KEY) || (++dropped > 1000))) {
				const int64_t time = (mPacket->pts != AV_NOPTS_VALUE) ? mPacket->pts : mPacket->dts;
				mNeedKey = false;
				if((time != AV_NOPTS_VALUE) && (time > mLatestKey)) {
					mKeyTooLate = true;
					av_packet_unref(mPacket);
					return QImage();
				}
			}
			if(!mNeedKey) avcodec_send_packet(mCodec, mPacket);
			// Only this one is wanted. The decoder would keep it until the next key frames
			// have come, and up to there everything had to be read.
			if(!mNeedKey && (mCodec->skip_frame == AVDISCARD_NONKEY) && (mPacket->flags & AV_PKT_FLAG_KEY)) {
				avcodec_send_packet(mCodec, nullptr);
				draining = true;
			}
		}
		av_packet_unref(mPacket);
	}

	return QImage();
}

QImage Film::convert(int maxSide)
{
	if((mFrame->width <= 0) || (mFrame->height <= 0)) return QImage();

	QSize size = displaySize();
	if(size.isEmpty()) size = QSize(mFrame->width, mFrame->height);
	if((maxSide > 0) && (qMax(size.width(), size.height()) > maxSide)) size.scale(maxSide, maxSide, Qt::KeepAspectRatio);
	size = size.expandedTo(QSize(1, 1));

	const QImage	 image	   = toRgb(mFrame, size);
	const QTransform transform = upright();

	return (image.isNull() || transform.isIdentity()) ? image : image.transformed(transform);
}

QList<qint64> Film::pictureTimes(qint64 &duration)
{
	QList<qint64> result;
	double		  now = 0.0;

	while(!mSource.stop() && (av_read_frame(mFormat, mPacket) >= 0)) {
		if(mPacket->stream_index == mStream->index) {
			// none given means as fast as possible, and minutes for one picture are damage
			const double length = mPacket->duration * av_q2d(mStream->time_base);
			result << static_cast<qint64>(now * 1000.0);
			now += ((length > 0.0) && (length <= 600.0)) ? length : 1.0 / 15.0;
		}
		av_packet_unref(mPacket);
	}
	duration = static_cast<qint64>(now * 1000.0);
	return result;
}

QImage Film::toRgb(const AVFrame *frame, const QSize &size)
{
	QImage image(size, QImage::Format_RGB32);
	if(image.isNull()) return QImage();

	mScaler = sws_getCachedContext(mScaler, frame->width, frame->height, static_cast<AVPixelFormat>(frame->format),
								   size.width(), size.height(), AV_PIX_FMT_BGRA, SWS_AREA, nullptr, nullptr, nullptr);
	if(mScaler == nullptr) return QImage();

	// HD is BT.709 unless the file says otherwise; swscale would assume BT.601
	int space = frame->colorspace;
	if(space == AVCOL_SPC_UNSPECIFIED) space = (frame->height >= 720) ? AVCOL_SPC_BT709 : AVCOL_SPC_SMPTE170M;
	const int fullRange = (frame->color_range == AVCOL_RANGE_JPEG) ? 1 : 0;
	sws_setColorspaceDetails(mScaler, sws_getCoefficients(space), fullRange, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);

	// An AVI has its colours in the header. FFmpeg hands them out once, with the first
	// packet, and after a jump everything would be black.
	const uint8_t *source[4] = {frame->data[0], frame->data[1], frame->data[2], frame->data[3]};
	std::array<uint32_t, 256> colours{};
	if((frame->format == AV_PIX_FMT_PAL8) && (mStream != nullptr) && (qstrcmp(mFormat->iformat->name, "avi") == 0) && (std::memcmp(frame->data[1], colours.data(), sizeof(colours)) == 0)) {
		const AVCodecParameters *par   = mStream->codecpar;
		const int				 bits  = par->bits_per_coded_sample;
		int						 bytes = par->extradata_size;
		static const char		 mark[] = "BottomUp";		// FFmpeg notes this behind them, with its end
		if((bytes >= static_cast<int>(sizeof(mark))) && (std::memcmp(par->extradata + bytes - sizeof(mark), mark, sizeof(mark)) == 0)) bytes -= static_cast<int>(sizeof(mark));
		const int count = ((bits >= 1) && (bits <= 8)) ? qMin(1 << bits, bytes / 4) : 0;
		for(int i = 0; i < count; i++) colours[i] = 0xff000000U | qFromLittleEndian<quint32>(par->extradata + bytes - (count - i) * 4);
		if(count == 0) for(size_t i = 0; i < colours.size(); i++) colours[i] = 0xff000000U | static_cast<uint32_t>(i * 0x010101U);		// none at all: grey
		source[1] = reinterpret_cast<const uint8_t *>(colours.data());
	}

	uint8_t	 *data[4]	  = {image.bits(), nullptr, nullptr, nullptr};
	const int lines[4]	  = {static_cast<int>(image.bytesPerLine()), 0, 0, 0};
	return (sws_scale(mScaler, source, frame->linesize, 0, frame->height, data, lines) > 0) ? image : QImage();
}

QImage Film::firstFrame(int maxSide)
{
	av_seek_frame(mFormat, mStream->index, 0, AVSEEK_FLAG_BACKWARD);
	avcodec_flush_buffers(mCodec);
	mCodec->skip_frame = AVDISCARD_DEFAULT;
	mNeedKey		   = false;

	return nextFrame(INT64_MIN, maxSide);
}

// The whole file is one picture
QImage Film::single(AVCodecID id, const QByteArray &data)
{
	const AVCodec *decoder = avcodec_find_decoder(id);

	mCodec	= (decoder == nullptr) ? nullptr : avcodec_alloc_context3(decoder);
	mPacket = av_packet_alloc();
	mFrame	= av_frame_alloc();
	if((mCodec == nullptr) || (mPacket == nullptr) || (mFrame == nullptr)) return QImage();
	mCodec->max_pixels	 = MaxPixels;
	mCodec->thread_count = 1;
	if((avcodec_open2(mCodec, decoder, nullptr) < 0) || (av_new_packet(mPacket, static_cast<int>(data.size())) < 0)) return QImage();
	std::memcpy(mPacket->data, data.constData(), static_cast<size_t>(data.size()));
	if((avcodec_send_packet(mCodec, mPacket) < 0) || (avcodec_receive_frame(mCodec, mFrame) < 0) || (mFrame->width <= 0) || (mFrame->height <= 0)) return QImage();

	return toRgb(mFrame, QSize(mFrame->width, mFrame->height));
}

QImage Film::photo()
{
	QImage image = nextFrame(INT64_MIN, 0);
	setColorProfile(image, sideData(AV_PKT_DATA_ICC_PROFILE));

	return image;
}

const AVStreamGroup *Film::tileGrid() const
{
	const AVStreamGroup *found = nullptr;
	bool				 plain = false;		// the main picture is no grid

	for(unsigned int i = 0; i < mFormat->nb_streams; i++) {
		if(mFormat->streams[i]->disposition & AV_DISPOSITION_DEFAULT) plain = true;
	}

	// the main picture is marked as default, others may be depth or gain maps
	for(unsigned int i = 0; i < mFormat->nb_stream_groups; i++) {
		const AVStreamGroup *group = mFormat->stream_groups[i];
		if(group->type != AV_STREAM_GROUP_PARAMS_TILE_GRID) continue;
		if(group->disposition & AV_DISPOSITION_DEFAULT) return group;
		if(found == nullptr) found = group;
	}

	return plain ? nullptr : found;
}

QImage Film::readTiles(const AVStreamGroup *group)
{
	const AVStreamGroupTileGrid *grid = group->params.tile_grid;

	if((grid->coded_width <= 0) || (grid->coded_height <= 0) || (static_cast<int64_t>(grid->coded_width) * grid->coded_height > MaxPixels)) return QImage();
	// FFmpeg takes these from the file as they are, and the canvas would grow to them
	if((grid->width <= 0) || (grid->height <= 0) || (grid->horizontal_offset < 0) || (grid->vertical_offset < 0) || (grid->width > grid->coded_width - grid->horizontal_offset) || (grid->height > grid->coded_height - grid->vertical_offset)) return QImage();

	QImage canvas(grid->coded_width, grid->coded_height, QImage::Format_RGB32);
	if(canvas.isNull()) return QImage();
	canvas.fill(qRgb(grid->background[0], grid->background[1], grid->background[2]));

	for(unsigned int i = 0; i < mFormat->nb_streams; i++) mFormat->streams[i]->discard = AVDISCARD_ALL;
	for(unsigned int i = 0; i < group->nb_streams; i++) group->streams[i]->discard = AVDISCARD_DEFAULT;
	av_seek_frame(mFormat, -1, 0, AVSEEK_FLAG_BACKWARD);

	QPainter   painter(&canvas);
	QSet<int>  done;
	while(!mSource.stop() && (done.size() < static_cast<int>(group->nb_streams)) && (av_read_frame(mFormat, mPacket) >= 0)) {
		int index = -1;
		for(unsigned int i = 0; i < group->nb_streams; i++) {
			if(group->streams[i]->index == mPacket->stream_index) index = static_cast<int>(i);
		}

		const AVCodecParameters *par	 = (index < 0) ? nullptr : group->streams[index]->codecpar;
		const AVCodec			*decoder = (par == nullptr) ? nullptr : avcodec_find_decoder(par->codec_id);
		if((decoder != nullptr) && !done.contains(index)) {
			AVCodecContext *codec = avcodec_alloc_context3(decoder);
			if(codec != nullptr) {
				codec->thread_count = 1;
				codec->max_pixels	= MaxPixels;
			}
			if((codec != nullptr) && (avcodec_parameters_to_context(codec, par) >= 0) && (avcodec_open2(codec, decoder, nullptr) == 0) && (avcodec_send_packet(codec, mPacket) == 0)) {
				avcodec_send_packet(codec, nullptr);
				if((avcodec_receive_frame(codec, mFrame) == 0) && (mFrame->width > 0) && (mFrame->height > 0)) {
					const QImage tile = toRgb(mFrame, QSize(mFrame->width, mFrame->height));
					for(unsigned int i = 0; i < grid->nb_tiles; i++) {
						if(tile.isNull()) break;
						if(static_cast<int>(grid->offsets[i].idx) == index) painter.drawImage(grid->offsets[i].horizontal, grid->offsets[i].vertical, tile);
					}
					if(!tile.isNull()) done.insert(index);
				}
			}
			avcodec_free_context(&codec);
		}
		av_packet_unref(mPacket);
	}
	painter.end();
	// a photo with holes would look like a good one
	if(done.size() < static_cast<int>(group->nb_streams)) return QImage();

	QImage image = canvas.copy(grid->horizontal_offset, grid->vertical_offset, grid->width, grid->height);

	const QTransform transform = uprightTransform(av_packet_side_data_get(grid->coded_side_data, grid->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX));
	if(!transform.isIdentity()) image = image.transformed(transform);

	const AVPacketSideData *icc = av_packet_side_data_get(grid->coded_side_data, grid->nb_coded_side_data, AV_PKT_DATA_ICC_PROFILE);
	if(icc == nullptr) icc = av_packet_side_data_get(group->streams[0]->codecpar->coded_side_data, group->streams[0]->codecpar->nb_coded_side_data, AV_PKT_DATA_ICC_PROFILE);
	setColorProfile(image, icc);

	return image;
}

QString language(const AVStream *stream)
{
	const AVDictionaryEntry *entry = av_dict_get(stream->metadata, "language", nullptr, 0);

	return ((entry == nullptr) || (qstrcmp(entry->value, "und") == 0)) ? QString() : QString::fromUtf8(entry->value);
}

void describeStreams(const AVFormatContext *format, MediaResult &result)
{
	QStringList audio, subtitles;

	for(unsigned int i = 0; i < format->nb_streams; i++) {
		const AVStream			*stream = format->streams[i];
		const AVCodecParameters *par	= stream->codecpar;

		if(par->codec_type == AVMEDIA_TYPE_AUDIO) {
			char layout[64] = "";
			av_channel_layout_describe(&par->ch_layout, layout, sizeof(layout));
			audio << QStringList({avcodec_get_name(par->codec_id), language(stream), QString::fromUtf8(layout)}).filter(QRegularExpression(".")).join(' ');
		} else if(par->codec_type == AVMEDIA_TYPE_SUBTITLE) {
			const QString lang = language(stream);
			subtitles << (lang.isEmpty() ? QString(avcodec_get_name(par->codec_id)) : lang);
		}
	}

	result.audio	 = audio.join(", ");
	result.subtitles = subtitles.join(", ");
}

// how much there is to see: 0 for a black or evenly coloured frame
double contrast(const QImage &image)
{
	const QImage small = image.scaled(32, 32, Qt::IgnoreAspectRatio, Qt::FastTransformation).convertToFormat(QImage::Format_Grayscale8);
	double		 sum   = 0.0, squares = 0.0;

	for(int y = 0; y < small.height(); y++) {
		const uchar *line = small.constScanLine(y);
		for(int x = 0; x < small.width(); x++) {
			sum		+= line[x];
			squares += static_cast<double>(line[x]) * line[x];
		}
	}

	const double count = small.width() * small.height();
	return squares / count - (sum / count) * (sum / count);
}

// The first clear picture in the first half makes the title
bool isBetterTitle(double value, double best, qint64 ms, qint64 duration)
{
	return (best < 400.0) && (value > best) && ((ms * 2 <= duration) || (best < 0.0));
}

// In the middle of the largest gap between the times that are known
qint64 farthest(QList<qint64> known, qint64 duration)
{
	qint64 best = 0, from = 0, place = duration / 2;

	known << duration;
	std::sort(known.begin(), known.end());
	for(const qint64 time : std::as_const(known)) {
		if((time - from > best) && (time <= duration)) {
			best  = time - from;
			place = from + best / 2;
		}
		from = qMax(from, time);
	}
	return place;
}

// What people wrote into a file of an Amiga
void describeIff(const AVFormatContext *format, MediaResult &result)
{
	const auto tag = [format](const char *name) {
		const AVDictionaryEntry *entry = av_dict_get(format->metadata, name, nullptr, 0);
		if(entry == nullptr) return QString();
		QString text = QString::fromLatin1(entry->value);
		for(QChar &c : text) if(!c.isPrint()) c = ' ';
		return text.simplified();
	};
	result.title  = tag("title").left(300);
	result.author = tag("artist").left(300);
	result.set("comment", tag("comment"));
	result.set("copyright", tag("copyright"));
}

// The picture that is shown at this time
int pictureAt(const QList<qint64> &starts, qint64 ms)
{
	return qMax(0, static_cast<int>(std::upper_bound(starts.cbegin(), starts.cend(), ms) - starts.cbegin()) - 1);
}

// Every picture of an animation is made from the one before, so there is no way to
// jump: it is decoded once from the start, and the wanted ones are given to "take".
void eachPicture(QIODevice *device, const StopFunction &stop, const QSet<int> &wanted, int maxSide, const std::function<void(int, const QImage &)> &take)
{
	// a new one: after going back the colours of the last pictures would stay
	device->seek(0);
	Film	  film(device, stop);
	qsizetype left = wanted.size();
	if(!film.open(false)) return;

	for(int i = 0; (left > 0) && !stop(); i++) {
		const QImage image = film.nextFrame(INT64_MIN, maxSide);
		if(image.isNull()) return;
		if(!wanted.contains(i)) continue;
		take(i, image);
		left--;
	}
}

} // namespace

void VideoReader::read(QIODevice *device, MediaResult &result, const MediaSettings &settings, const StopFunction &stop, const QList<qint64> &times, const std::function<void()> &progress, qint64 titleMs)
{
	av_log_set_level(AV_LOG_QUIET);

	Film film(device, stop);
	if(!film.open(false)) {
		result.error = film.error();
		return;
	}
	film.setHasty();

	QSize size = film.displaySize();
	if(film.upright().m11() == 0.0) size.transpose();

	const AVRational rate = av_guess_frame_rate(film.format(), film.stream(), nullptr);

	result.width	  = size.width();
	result.height	  = size.height();
	result.codec	  = avcodec_get_name(film.codec()->codec_id);
	result.durationMs = film.durationMs();
	result.frameRate  = (rate.den > 0) ? av_q2d(rate) : 0.0;
	describeStreams(film.format(), result);

	QImage title;
	double titleContrast = -1.0;
	const auto add = [&](const QImage &image, qint64 ms) {
		MediaPreview preview = MediaReader::makePreview(image, MediaPreview::Frame, settings.frameSize, settings.quality);
		preview.position = static_cast<int>(result.previews.size());
		preview.timeMs	 = ms;
		result.previews.append(preview);
		if(progress) progress();

		const double value = contrast(image);
		if(isBetterTitle(value, titleContrast, ms, result.durationMs)) {
			title		  = image;
			titleContrast = value;
		}
	};

	const int	 decodeSize = qMax(settings.frameSize, settings.thumbSize);
	const qint64 titleTime	= (titleMs == 1) ? 0 : titleMs;		// the very first one: 0 would mean that nobody chose it
	const auto	 inOrder	= [&result] {
		std::sort(result.previews.begin(), result.previews.end(), [](const MediaPreview &a, const MediaPreview &b) { return a.timeMs < b.timeMs; });
		for(int i = 0; i < result.previews.size(); i++) result.previews[i].position = i;
	};

	if(film.isIff()) {
		describeIff(film.format(), result);
		const QList<qint64> starts = film.pictureTimes(result.durationMs);
		const int			count  = static_cast<int>(starts.size());
		result.width	 = film.stream()->codecpar->width;
		result.height	 = film.stream()->codecpar->height;
		result.frameRate = (result.durationMs > 0) ? count * 1000.0 / static_cast<double>(result.durationMs) : 0.0;
		QSet<int> wanted;
		for(const qint64 time : times) if(time <= result.durationMs) wanted << pictureAt(starts, time);
		const bool chosen = !wanted.isEmpty();
		for(int i = 1; !chosen && (i <= settings.framesPerVideo); i++) wanted << static_cast<int>(static_cast<qint64>(count) * i / (settings.framesPerVideo + 1));
		if(!chosen && (titleMs > 0) && (titleMs <= result.durationMs) && !wanted.isEmpty()) {
			const int picture = pictureAt(starts, titleMs);
			wanted.remove(*std::min_element(wanted.cbegin(), wanted.cend(), [picture](int a, int b) { return qAbs(a - picture) < qAbs(b - picture); }));
			wanted << picture;
		}
		if(count > 0) eachPicture(device, stop, wanted, decodeSize, [&](int i, const QImage &image) { add(image, starts.value(i)); });
	} else if(!times.isEmpty()) {
		int64_t last = AV_NOPTS_VALUE;
		for(const qint64 time : times) {
			if(stop() || ((result.durationMs > 0) && (time > result.durationMs))) break;
			const QImage image = film.frameAt(time, true, decodeSize);
			if(image.isNull() || ((last != AV_NOPTS_VALUE) && (film.timestamp() == last))) continue;
			last = film.timestamp();
			add(image, film.timeMs(time));
		}
		// somebody has chosen them, some of them are not enough
		if(stop() || film.isTooSlow()) {
			result.previews.clear();
			result.error = QCoreApplication::translate("ScanJob", "Reading took too long");
			return;
		}
	}

	if(result.previews.isEmpty() && !film.isIff() && (result.durationMs > 0) && !stop()) {
		// leave out the very first and last moment
		const qint64 step  = result.durationMs / (settings.framesPerVideo + 1);
		const bool	 exact = (step < 10000);
		// the one that somebody chose takes the place of the nearest
		const bool	 hasTitle = (titleMs > 0) && (titleMs <= result.durationMs) && (step > 0);
		const int	 titleAt  = hasTitle ? static_cast<int>(qBound(qint64(1), (titleMs + step / 2) / step, qint64(settings.framesPerVideo))) : 0;

		int64_t last = AV_NOPTS_VALUE;
		for(int i = 1; (i <= settings.framesPerVideo) && !stop() && !film.isTooSlow(); i++) {
			const qint64 time  = (i == titleAt) ? titleTime : step * i;
			QImage		 image = film.frameAt(time, exact || (i == titleAt), decodeSize);
			if(image.isNull() && !exact) image = film.frameAt(time, true, decodeSize);
			if(image.isNull()) continue;
			// very short, or few key frames: the same picture once is enough
			if((last != AV_NOPTS_VALUE) && (film.timestamp() == last)) continue;
			last = film.timestamp();
			add(image, film.timeMs(time));
		}
		inOrder();		// others are from the key frame before their time, which may be before the chosen one
	}

	if(film.isTooSlow() && !stop()) {
		// what is near the beginning is better than nothing
		if(progress) progress();
		Film start(device, stop);
		device->seek(0);
		if(start.open(false)) {
			start.setMost(MostAtStart);
			int64_t last = AV_NOPTS_VALUE;
			// as far as that much of the file reaches
			const double reach = static_cast<double>(result.durationMs) * qMin(1.0, 0.8 * MostAtStart / static_cast<double>(device->size()));
			const qint64 step  = qBound(qint64(1), static_cast<qint64>(reach) / (settings.framesPerVideo + 1), qint64(10000));
			for(int i = 1; (i <= qMax(1, settings.framesPerVideo)) && !stop() && !start.isTooSlow(); i++) {
				const bool	 title = (titleMs > 0) && (static_cast<double>(titleTime) <= reach) && (i == qBound(qint64(1), (titleTime + step / 2) / step, qint64(qMax(1, settings.framesPerVideo))));
				const qint64 time  = title ? titleTime : step * i;
				QImage		 image = start.frameAt(time, title, decodeSize);
				if(image.isNull()) image = start.frameAt(time, true, decodeSize);
				if(image.isNull() || ((last != AV_NOPTS_VALUE) && (start.timestamp() <= last))) continue;
				last = start.timestamp();
				const qint64 ms = start.timeMs(time);
				if(std::none_of(result.previews.cbegin(), result.previews.cend(), [ms](const MediaPreview &known) { return known.timeMs == ms; })) add(image, ms);
			}
		}
		inOrder();
	}
	result.tooSlow = film.isTooSlow() && !stop();		// has something, but the user has to know

	if(result.previews.isEmpty() && !film.isIff() && !film.isTooSlow() && !stop()) {
		// no length or no index: at least the beginning
		const QImage image = film.firstFrame(decodeSize);
		if(!image.isNull()) add(image, 0);
	}

	if(title.isNull()) {
		result.error = QCoreApplication::translate("MediaReader", "No picture could be decoded");
		return;
	}

	result.previews.prepend(MediaReader::makePreview(title, MediaPreview::Thumb, settings.thumbSize, settings.quality));
	result.ok = true;
}

int VideoReader::titleFrame(const QList<MediaPreview> &frames, qint64 durationMs)
{
	int	   result = -1;
	double best	  = -1.0;

	for(int i = 0; i < frames.size(); i++) {
		const QImage image = QImage::fromData(frames.at(i).jpeg);
		const double value = image.isNull() ? -1.0 : contrast(image);
		if(!isBetterTitle(value, best, frames.at(i).timeMs, durationMs)) continue;
		best   = value;
		result = i;
	}
	return (result < 0) ? (frames.isEmpty() ? -1 : 0) : result;
}

QString VideoReader::readFrames(QIODevice *device, int count, QList<qint64> known, const MediaSettings &settings, const StopFunction &stop, const std::function<void(const MediaPreview &)> &found)
{
	av_log_set_level(AV_LOG_QUIET);
	device->seek(0);

	Film film(device, stop);
	if(!film.open(false)) return film.error();

	const int	 decodeSize = qMax(settings.frameSize, settings.thumbSize);
	QSet<qint64> have(known.cbegin(), known.cend());
	int			 pictures	= 0;
	const auto	 give		= [&](const QImage &image, qint64 ms) {
		MediaPreview preview = MediaReader::makePreview(image, MediaPreview::Frame, settings.frameSize, settings.quality);
		preview.timeMs = ms;
		have << ms;
		pictures++;
		found(preview);
	};

	if(film.isIff()) {
		qint64				duration = 0;
		const QList<qint64> starts	 = film.pictureTimes(duration);
		QSet<int>			wanted;
		for(int i = 0; (i < count * 3) && (wanted.size() < count) && !starts.isEmpty(); i++) {
			const qint64 time  = farthest(known, duration);
			const int	 place = pictureAt(starts, time);
			known << time;
			if(!have.contains(starts.at(place))) wanted << place;
		}
		eachPicture(device, stop, wanted, decodeSize, [&](int i, const QImage &image) { give(image, starts.at(i)); });
	} else {
		const qint64 duration = film.durationMs();
		if(duration <= 0) return QCoreApplication::translate("MediaReader", "The film does not say how long it is");
		QList<qint64> wanted;
		for(int i = 0; i < count; i++) {
			wanted << farthest(known, duration);
			known << wanted.constLast();
		}
		std::sort(wanted.begin(), wanted.end());		// the drive goes one way only
		for(const qint64 time : std::as_const(wanted)) {
			if(stop()) break;
			// a key frame is there at once, but often it is one that is known already
			QImage image = film.frameAt(time, false, decodeSize);
			if(image.isNull() || have.contains(film.timeMs(time))) image = film.frameAt(time, true, decodeSize);
			if(!image.isNull() && !have.contains(film.timeMs(time))) give(image, film.timeMs(time));
		}
	}
	return ((pictures > 0) || stop()) ? QString() : QCoreApplication::translate("MediaReader", "There are no other pictures in this film");
}

static qint64 soundStart(AVFormatContext *format, int index, qint64 size)
{
	AVPacket *packet = av_packet_alloc();
	qint64	  start	 = 0;

	for(int i = 0; (packet != nullptr) && (i < 100) && (av_read_frame(format, packet) >= 0); i++) {
		const bool found = (packet->stream_index == index) && (packet->pos >= 0);
		if(found) start = packet->pos;
		av_packet_unref(packet);
		if(found) break;
	}
	av_packet_free(&packet);

	return (start < size) ? start : 0;
}

// Without a header with the length FFmpeg concludes it from the first frames. With
// a variable bit rate that may be off by a factor of ten. Returns bytes per second. The
// sound begins at "start", tags and the cover are before it.
static double measuredRate(AVFormatContext *format, int index, qint64 start, qint64 size, double assumed)
{
	const AVRational base	= format->streams[index]->time_base;
	AVPacket		*packet = av_packet_alloc();
	double			 bytes = 0.0, seconds = 0.0;

	for(const double place : {0.5, 0.25, 0.75}) {
		if((packet == nullptr) || (av_seek_frame(format, -1, start + static_cast<int64_t>(size * place), AVSEEK_FLAG_BYTE) < 0)) break;
		double part	  = 0.0;
		bool   first = true;		// may begin in the middle of a frame
		while((part < 48 * 1024) && (av_read_frame(format, packet) >= 0)) {
			if((packet->stream_index == index) && (packet->duration > 0)) {
				if(!first) {
					part	+= packet->size;
					seconds += packet->duration * av_q2d(base);
				}
				first = false;
			}
			av_packet_unref(packet);
		}
		bytes += part;
		// constant, as in most of these files: one look is enough
		if((seconds > 0.0) && (std::abs(bytes / seconds - assumed) < assumed * 0.03)) break;
	}
	av_packet_free(&packet);

	return (seconds > 0.0) ? bytes / seconds : assumed;
}

QByteArray VideoReader::readAudio(QIODevice *device, MediaResult &result, const StopFunction &stop, const ReadOptions &options)
{
	av_log_set_level(AV_LOG_QUIET);

	Film film(device, stop);
	const QFile *file = qobject_cast<QFile *>(device);
	if(!film.openFormat(64 * 1024, 256 * 1024, (file == nullptr) ? QByteArray() : "x." + QFileInfo(*file).suffix().toLatin1())) {
		result.error = film.error();
		return QByteArray();
	}

	const AVFormatContext *format = film.format();
	const int			   index  = av_find_best_stream(film.format(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
	if(index < 0) {
		result.error = QCoreApplication::translate("MediaReader", "No sound in this file");
		return QByteArray();
	}
	const AVStream			*stream = format->streams[index];
	const AVCodecParameters *par	= stream->codecpar;

	result.codec = avcodec_get_name(par->codec_id);
	if(result.codec.startsWith("pcm_")) result.codec = "pcm";
	if(format->duration > 0)	   result.durationMs = format->duration / (AV_TIME_BASE / 1000);
	else if(stream->duration > 0) result.durationMs = av_rescale_q(stream->duration, stream->time_base, AVRational{1, 1000});
	const int64_t rate = (par->bit_rate > 0) ? par->bit_rate : format->bit_rate;
	result.bitRate = static_cast<int>(qBound(int64_t(0), rate / 1000, int64_t(1000000)));

	if((format->duration_estimation_method == AVFMT_DURATION_FROM_BITRATE) && (format->bit_rate > 0) && (device->size() > 512 * 1024) && !stop()) {
		const qint64 start	  = soundStart(film.format(), index, device->size());
		const qint64 size	  = device->size() - start;
		const double measured = measuredRate(film.format(), index, start, size, format->bit_rate / 8.0);
		result.durationMs	  = qRound64(size / measured * 1000.0);
		result.bitRate		  = qRound(measured * 8.0 / 1000.0);
	}

	char layout[64] = "";
	av_channel_layout_describe(&par->ch_layout, layout, sizeof(layout));
	QStringList audio = {QString::fromUtf8(layout)};
	if(par->sample_rate > 0) audio << QString("%1 kHz").arg(par->sample_rate / 1000.0);
	if(par->bits_per_raw_sample > 16) audio << QString("%1 bit").arg(par->bits_per_raw_sample);
	result.audio = audio.filter(QRegularExpression(".")).join(", ");

	// in Ogg files the tags belong to the stream
	const auto tag = [&](const char *name) {
		for(const AVDictionary *tags : {format->metadata, stream->metadata}) {
			const AVDictionaryEntry *entry = av_dict_get(tags, name, nullptr, 0);
			if((entry == nullptr) || (entry->value[0] == '\0')) continue;
			const QByteArrayView value(entry->value);
			return (value.isValidUtf8() ? QString::fromUtf8(value) : QString::fromLatin1(value)).simplified().left(300);
		}
		return QString();
	};
	result.title  = tag("title");
	result.author = tag("artist");
	if(result.author.isEmpty()) result.author = tag("album_artist");
	result.album = tag("album");
	const QString year = tag("date").isEmpty() ? tag("WM/Year") : tag("date");
	QStringList	  info = {year.left(4), tag("genre")};
	if(!tag("track").isEmpty()) info << QCoreApplication::translate("MediaReader", "Track %1").arg(tag("track"));
	info.removeAll(QString());
	result.info = info.join(", ");
	result.ok	= true;
	if(film.isIff()) describeIff(format, result);

	for(unsigned int i = 0; (i < format->nb_streams) && !stop(); i++) {
		const AVStream *picture = format->streams[i];
		if(!(picture->disposition & AV_DISPOSITION_ATTACHED_PIC) || (picture->attached_pic.size <= 0)) continue;

		const QByteArray cover(reinterpret_cast<const char *>(picture->attached_pic.data), picture->attached_pic.size);
		result.coverKey = QCryptographicHash::hash(cover, QCryptographicHash::Sha1);
		if(options.wantCover && !options.wantCover(result.coverKey)) break;
		return cover;
	}

	return QByteArray();
}

QImage VideoReader::readImage(QIODevice *device, MediaResult &result, const StopFunction &stop, const ReadOptions &options)
{
	av_log_set_level(AV_LOG_QUIET);

	Film film(device, stop);
	if(!film.open(true)) return QImage();

	result.codec = avcodec_get_name(film.codec()->codec_id);
	const AVStreamGroup *tiles = film.tileGrid();
	const int64_t		 pixels = (tiles != nullptr) ? static_cast<int64_t>(tiles->params.tile_grid->coded_width) * tiles->params.tile_grid->coded_height
													 : static_cast<int64_t>(film.codec()->width) * film.codec()->height;
	if((pixels > LargePixels) && options.large && !options.large()) return QImage();
	const QImage		 image = (tiles != nullptr) ? film.readTiles(tiles) : film.photo();
	result.width  = image.width();
	result.height = image.height();
	if(film.isIff()) {
		describeIff(film.format(), result);
		if(!image.isNull()) {
			result.width  = film.stream()->codecpar->width;
			result.height = film.stream()->codecpar->height;
		}
	}
	return image;
}

QImage VideoReader::readTarga(const QByteArray &data, MediaResult &result, const ReadOptions &options)
{
	av_log_set_level(AV_LOG_QUIET);

	const auto	  number = [&data](int i) { return static_cast<uchar>(data.at(i)) | (static_cast<uchar>(data.at(i + 1)) << 8); };
	const int64_t pixels = static_cast<int64_t>(number(12)) * number(14);
	if((data.size() > INT_MAX / 2) || (pixels > MaxPixels)) return QImage();
	if((pixels > LargePixels) && options.large && !options.large()) return QImage();

	const StopFunction never = [] { return false; };
	Film			   film(nullptr, never);
	const QImage	   image = film.single(AV_CODEC_ID_TARGA, data);
	result.codec  = "tga";
	result.width  = image.width();
	result.height = image.height();
	return image;
}
