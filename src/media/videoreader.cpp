// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "videoreader.h"

#include <QColorSpace>
#include <QPainter>
#include <QSet>
#include <QCoreApplication>
#include <QIODevice>
#include <QRegularExpression>
#include <QStringList>
#include <QTransform>

#include <cmath>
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
};

int readSource(void *opaque, uint8_t *buffer, int size)
{
	Source *source = static_cast<Source *>(opaque);

	if(source->stop()) return AVERROR_EXIT;

	const qint64 count = source->device->read(reinterpret_cast<char *>(buffer), size);

	if(count < 0)  return AVERROR(EIO);
	if(count == 0) return AVERROR_EOF;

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

// An opened file with its best video stream and decoder
class Film
{
	public:
		Film(QIODevice *device, const StopFunction &stop) : mSource{device, stop} {}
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

		Film(const Film &) = delete;
		Film &operator=(const Film &) = delete;

		bool open();

		QString			 error() const { return mError; }
		AVFormatContext *format() const { return mFormat; }
		AVStream		*stream() const { return mStream; }
		AVCodecContext	*codec() const { return mCodec; }

		QSize  displaySize() const;
		int	   rotation() const;
		qint64 durationMs() const;

		// "exact" decodes up to the given time, otherwise the key frame before it
		QImage frameAt(qint64 ms, bool exact, int maxSide);
		QImage nextFrame(int64_t target, int maxSide);

		// HEIC photos consist of many tiles, each in a stream of its own
		const AVStreamGroup *tileGrid() const;
		QImage				 readTiles(const AVStreamGroup *group);

	private:
		Source			 mSource;
		AVIOContext		*mIO	 = nullptr;
		AVFormatContext *mFormat = nullptr;
		AVStream		*mStream = nullptr;
		AVCodecContext	*mCodec	 = nullptr;
		AVPacket		*mPacket = nullptr;
		AVFrame			*mFrame	 = nullptr;
		SwsContext		*mScaler = nullptr;
		QString			 mError;

		bool   fail(const QString &text) { mError = text; return false; }
		QImage convert(int maxSide);
		QImage toRgb(const AVFrame *frame, const QSize &size);
};

bool Film::open()
{
	const int bufferSize = 256 * 1024;
	uint8_t	 *buffer	 = static_cast<uint8_t *>(av_malloc(bufferSize));

	mIO = avio_alloc_context(buffer, bufferSize, 0, &mSource, readSource, nullptr, seekSource);
	if(mIO == nullptr) {
		av_free(buffer);
		return fail(QCoreApplication::translate("MediaReader", "Out of memory"));
	}

	mFormat = avformat_alloc_context();
	mFormat->pb = mIO;
	mFormat->flags |= AVFMT_FLAG_CUSTOM_IO;
	mFormat->interrupt_callback.callback = interrupted;
	mFormat->interrupt_callback.opaque	 = &mSource;

	int res = avformat_open_input(&mFormat, nullptr, nullptr, nullptr);
	if(res < 0) return fail(errorText(res));

	res = avformat_find_stream_info(mFormat, nullptr);
	if(res < 0) return fail(errorText(res));

	const AVCodec *decoder = nullptr;
	const int	   index   = av_find_best_stream(mFormat, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
	if((index < 0) || (decoder == nullptr)) return fail(QCoreApplication::translate("MediaReader", "No readable video stream"));

	mStream = mFormat->streams[index];
	for(unsigned int i = 0; i < mFormat->nb_streams; i++) {
		if(static_cast<int>(i) != index) mFormat->streams[i]->discard = AVDISCARD_ALL;
	}

	mCodec = avcodec_alloc_context3(decoder);
	avcodec_parameters_to_context(mCodec, mStream->codecpar);
	mCodec->pkt_timebase = mStream->time_base;
	mCodec->thread_count = 2;		// several films are read at the same time

	res = avcodec_open2(mCodec, decoder, nullptr);
	if(res < 0) return fail(errorText(res));

	mPacket = av_packet_alloc();
	mFrame	= av_frame_alloc();

	return true;
}

QSize Film::displaySize() const
{
	int				 width	= mStream->codecpar->width;
	const int		 height = mStream->codecpar->height;
	const AVRational sar	= av_guess_sample_aspect_ratio(mFormat, mStream, nullptr);

	if((sar.num > 0) && (sar.den > 0)) width = static_cast<int>(std::lround(width * av_q2d(sar)));

	return QSize(width, height);
}

int Film::rotation() const
{
	const AVPacketSideData *data = av_packet_side_data_get(mStream->codecpar->coded_side_data, mStream->codecpar->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX);

	if((data == nullptr) || (data->size < 9 * sizeof(int32_t))) return 0;

	const double angle = av_display_rotation_get(reinterpret_cast<const int32_t *>(data->data));
	if(std::isnan(angle)) return 0;

	return ((static_cast<int>(std::lround(-angle / 90.0)) * 90) % 360 + 360) % 360;
}

qint64 Film::durationMs() const
{
	if(mFormat->duration > 0) return mFormat->duration / (AV_TIME_BASE / 1000);
	if(mStream->duration > 0) return av_rescale_q(mStream->duration, mStream->time_base, AVRational{1, 1000});

	return 0;
}

QImage Film::frameAt(qint64 ms, bool exact, int maxSide)
{
	int64_t target = av_rescale_q(ms, AVRational{1, 1000}, mStream->time_base);
	if(mStream->start_time != AV_NOPTS_VALUE) target += mStream->start_time;

	if(av_seek_frame(mFormat, mStream->index, target, AVSEEK_FLAG_BACKWARD) < 0) return QImage();
	avcodec_flush_buffers(mCodec);
	mCodec->skip_frame = exact ? AVDISCARD_DEFAULT : AVDISCARD_NONKEY;

	return nextFrame(exact ? target : INT64_MIN, maxSide);
}

QImage Film::nextFrame(int64_t target, int maxSide)
{
	bool draining = false;

	while(!mSource.stop()) {
		const int res = avcodec_receive_frame(mCodec, mFrame);

		if(res == 0) {
			if((target == INT64_MIN) || (mFrame->best_effort_timestamp == AV_NOPTS_VALUE) || (mFrame->best_effort_timestamp >= target)) {
				return convert(maxSide);
			}
			continue;
		}
		if(res != AVERROR(EAGAIN)) break;		// end of file or error

		if(draining) break;
		if(av_read_frame(mFormat, mPacket) < 0) {
			avcodec_send_packet(mCodec, nullptr);
			draining = true;
			continue;
		}
		// damaged packets are skipped, the next one may be fine
		if(mPacket->stream_index == mStream->index) avcodec_send_packet(mCodec, mPacket);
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

	const QImage image = toRgb(mFrame, size);
	const int	 angle = rotation();

	return (angle == 0) ? image : image.transformed(QTransform().rotate(angle));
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

	uint8_t	 *data[4]	  = {image.bits(), nullptr, nullptr, nullptr};
	const int lines[4]	  = {static_cast<int>(image.bytesPerLine()), 0, 0, 0};
	sws_scale(mScaler, frame->data, frame->linesize, 0, frame->height, data, lines);

	return image;
}

const AVStreamGroup *Film::tileGrid() const
{
	const AVStreamGroup *found = nullptr;

	// the main picture is marked as default, others may be depth or gain maps
	for(unsigned int i = 0; i < mFormat->nb_stream_groups; i++) {
		const AVStreamGroup *group = mFormat->stream_groups[i];
		if(group->type != AV_STREAM_GROUP_PARAMS_TILE_GRID) continue;
		if((found == nullptr) || (group->disposition & AV_DISPOSITION_DEFAULT)) found = group;
	}

	return found;
}

QImage Film::readTiles(const AVStreamGroup *group)
{
	const AVStreamGroupTileGrid *grid = group->params.tile_grid;

	if((grid->coded_width <= 0) || (grid->coded_height <= 0) || (static_cast<qint64>(grid->coded_width) * grid->coded_height > 400000000LL)) return QImage();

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
			avcodec_parameters_to_context(codec, par);
			codec->thread_count = 1;
			if((avcodec_open2(codec, decoder, nullptr) == 0) && (avcodec_send_packet(codec, mPacket) == 0)) {
				avcodec_send_packet(codec, nullptr);
				if((avcodec_receive_frame(codec, mFrame) == 0) && (mFrame->width > 0) && (mFrame->height > 0)) {
					const QImage tile = toRgb(mFrame, QSize(mFrame->width, mFrame->height));
					for(unsigned int i = 0; i < grid->nb_tiles; i++) {
						if(static_cast<int>(grid->offsets[i].idx) == index) painter.drawImage(grid->offsets[i].horizontal, grid->offsets[i].vertical, tile);
					}
					done.insert(index);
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

	const AVPacketSideData *matrix = av_packet_side_data_get(grid->coded_side_data, grid->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX);
	if((matrix != nullptr) && (matrix->size >= 9 * sizeof(int32_t))) {
		const double angle = av_display_rotation_get(reinterpret_cast<const int32_t *>(matrix->data));
		if(!std::isnan(angle)) image = image.transformed(QTransform().rotate(-std::lround(angle / 90.0) * 90.0));
	}

	const AVPacketSideData *icc = av_packet_side_data_get(grid->coded_side_data, grid->nb_coded_side_data, AV_PKT_DATA_ICC_PROFILE);
	if(icc == nullptr) icc = av_packet_side_data_get(group->streams[0]->codecpar->coded_side_data, group->streams[0]->codecpar->nb_coded_side_data, AV_PKT_DATA_ICC_PROFILE);
	if(icc != nullptr) image.setColorSpace(QColorSpace::fromIccProfile(QByteArray(reinterpret_cast<const char *>(icc->data), static_cast<int>(icc->size))));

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

} // namespace

void VideoReader::read(QIODevice *device, MediaResult &result, const MediaSettings &settings, const StopFunction &stop)
{
	av_log_set_level(AV_LOG_QUIET);

	Film film(device, stop);
	if(!film.open()) {
		result.error = film.error();
		return;
	}

	QSize size = film.displaySize();
	if(film.rotation() % 180 != 0) size.transpose();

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

		// the first clear frame in the first half makes the title picture
		const double value = contrast(image);
		if((titleContrast < 400.0) && (value > titleContrast) && ((ms * 2 <= result.durationMs) || title.isNull())) {
			title		  = image;
			titleContrast = value;
		}
	};

	const int decodeSize = qMax(settings.frameSize, settings.thumbSize);

	if(result.durationMs > 0) {
		// leave out the very first and last moment
		const qint64 step  = result.durationMs / (settings.framesPerVideo + 1);
		const bool	 exact = (step < 10000);

		for(int i = 1; (i <= settings.framesPerVideo) && !stop(); i++) {
			QImage image = film.frameAt(step * i, exact, decodeSize);
			if(image.isNull() && !exact) image = film.frameAt(step * i, true, decodeSize);
			if(!image.isNull()) add(image, step * i);
		}
	}

	if(result.previews.isEmpty() && !stop()) {
		// no length or no index: at least the beginning
		av_seek_frame(film.format(), film.stream()->index, 0, AVSEEK_FLAG_BACKWARD);
		avcodec_flush_buffers(film.codec());
		film.codec()->skip_frame = AVDISCARD_DEFAULT;
		const QImage image = film.nextFrame(INT64_MIN, decodeSize);
		if(!image.isNull()) add(image, 0);
	}

	if(title.isNull()) {
		result.error = QCoreApplication::translate("MediaReader", "No picture could be decoded");
		return;
	}

	result.previews.prepend(MediaReader::makePreview(title, MediaPreview::Thumb, settings.thumbSize, settings.quality));
	result.ok = true;
}

QImage VideoReader::readImage(QIODevice *device, QString &codec, const StopFunction &stop)
{
	av_log_set_level(AV_LOG_QUIET);

	Film film(device, stop);
	if(!film.open()) return QImage();

	codec = avcodec_get_name(film.codec()->codec_id);
	const AVStreamGroup *tiles = film.tileGrid();
	return (tiles != nullptr) ? film.readTiles(tiles) : film.nextFrame(INT64_MIN, 0);
}
