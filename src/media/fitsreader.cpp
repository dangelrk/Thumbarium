// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "fitsreader.h"

#include "photometadata.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QHash>
#include <QRegularExpression>
#include <QTimeZone>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

static const qint64 Block	  = 2880;		// everything comes in these
static const int	CardSize  = 80;
static const int	MostParts = 100;		// pictures and tables in one file
static const int	MostBlocks = 2000;		// of one header
static const qint64 MaxSide	  = 1000000;

typedef QHash<QString, QString> Header;

bool FitsReader::isFits(const QByteArray &head)
{
	return head.startsWith("SIMPLE  =");
}

// "'O''Neill '" or "15. / seconds"
static QString valueOf(const QByteArray &card)
{
	const QString text = QString::fromLatin1(card.mid(10)).trimmed();

	if(!text.startsWith('\'')) return text.section('/', 0, 0).trimmed();
	QString result;
	for(qsizetype i = 1; i < text.size(); i++) {
		if(text.at(i) == '\'') {
			if((i + 1 >= text.size()) || (text.at(i + 1) != '\'')) break;
			i++;
		}
		result += text.at(i);
	}
	return result.trimmed();
}

// false if it has no end
static bool readHeader(const QByteArray &data, qint64 &position, Header &header)
{
	header.clear();
	for(int block = 0; (block < MostBlocks) && (position + Block <= data.size()); block++, position += Block) {
		for(int i = 0; i < Block; i += CardSize) {
			const QByteArray card = data.mid(position + i, CardSize);
			const QByteArray key  = card.left(8).trimmed();
			if(key == "END") {
				position += Block;
				return true;
			}
			if((card.mid(8, 2) == "= ") && !header.contains(QString::fromLatin1(key))) header.insert(QString::fromLatin1(key), valueOf(card));
		}
	}
	return false;
}

static std::optional<double> number(const Header &header, const QString &key)
{
	bool		 ok	   = false;
	const double value = header.value(key).replace('D', 'E').toDouble(&ok);		// as in Fortran

	return (ok && std::isfinite(value)) ? std::optional<double>(value) : std::nullopt;
}

static std::optional<double> number(const Header &header, const QStringList &keys)
{
	for(const QString &key : keys) if(const auto value = number(header, key)) return value;
	return std::nullopt;
}

static qint64 whole(const Header &header, const QString &key, qint64 none)
{
	bool		 ok	   = false;
	const qint64 value = header.value(key).toLongLong(&ok);

	return ok ? value : none;
}

// Degrees, or "52 14 40.5" and "-12:30:00"
static std::optional<double> degrees(const Header &header, const QStringList &keys)
{
	for(const QString &key : keys) {
		if(const auto value = number(header, key)) return value;
		const QStringList parts = header.value(key).split(QRegularExpression("[\\s:]+"), Qt::SkipEmptyParts);
		if((parts.size() < 2) || (parts.size() > 3)) continue;
		double value = 0.0, unit = 1.0;
		bool   ok	 = true;
		for(const QString &part : parts) {
			bool fine = false;
			value += std::abs(part.toDouble(&fine)) / unit;
			ok	   = ok && fine;
			unit *= 60.0;
		}
		if(ok && std::isfinite(value)) return parts.constFirst().startsWith('-') ? -value : value;
	}
	return std::nullopt;
}

// "20h 58m 46s, +44° 20' 03\""
static QString skyPosition(double ra, double dec)
{
	const qint64 time = qRound64(ra / 15.0 * 3600.0) % (24 * 3600), angle = qRound64(std::abs(dec) * 3600.0);
	const QChar	 zero = '0';

	return QString("%1h %2m %3s, %4%5%6 %7' %8\"").arg(time / 3600, 2, 10, zero).arg(time / 60 % 60, 2, 10, zero).arg(time % 60, 2, 10, zero)
		.arg((dec < 0.0) ? '-' : '+').arg(angle / 3600, 2, 10, zero).arg(QChar(0xb0)).arg(angle / 60 % 60, 2, 10, zero).arg(angle % 60, 2, 10, zero);
}

static void readDetails(const Header &header, MediaResult &result)
{
	const QString telescope = header.value("TELESCOP"), instrument = header.value("INSTRUME");

	result.codec  = "fits";
	result.title  = header.value("OBJECT").simplified().left(1000);
	result.camera = (instrument.isEmpty() ? telescope : instrument).simplified().left(1000);
	if(telescope != result.camera) result.set("telescope", telescope);
	result.set("filter", header.value("FILTER"));
	result.set("frametype", header.contains("IMAGETYP") ? header.value("IMAGETYP") : header.value("FRAME"));
	result.set("photographer", header.value("OBSERVER"));
	result.set("software", header.contains("SWCREATE") ? header.value("SWCREATE") : header.value("CREATOR"));
	result.set("exposure", PhotoMetadata::exposure(number(header, {"EXPTIME", "EXPOSURE"}).value_or(0.0)));
	result.set("focal", PhotoMetadata::focal(number(header, "FOCALLEN").value_or(0.0)));
	if(const auto gain = number(header, "GAIN"); gain && (*gain >= 0.0)) result.set("gain", QString::number(*gain, 'g', 8));
	if(const auto heat = number(header, {"CCD-TEMP", "DET-TEMP"}); heat && (*heat > -273.0) && (*heat < 200.0)) result.set("temperature", QString::number(qRound(*heat * 10.0) / 10.0));
	if(const auto frames = number(header, {"STACKCNT", "NCOMBINE"}); frames && (*frames >= 1.0) && (*frames < 1e9)) result.set("frames", QString::number(qRound64(*frames)));

	const auto ra = number(header, "RA"), dec = number(header, "DEC");
	if(ra && dec && (*ra >= 0.0) && (*ra <= 360.0) && (std::abs(*dec) <= 90.0)) result.set("sky", skyPosition(*ra, *dec));

	const auto latitude = degrees(header, {"SITELAT", "OBSLAT", "LAT-OBS"}), longitude = degrees(header, {"SITELONG", "OBSLONG", "LONG-OBS"});
	if(latitude && longitude && (std::abs(*latitude) <= 90.0) && (std::abs(*longitude) <= 180.0) && ((*latitude != 0.0) || (*longitude != 0.0))) {
		result.latitude	 = *latitude;
		result.longitude = *longitude;
	}

	// World time by definition, but photos have that of the place. DWARFLAB writes that
	// here, too.
	const bool	  local = header.contains("DATE-LOC");
	const QString text	= header.value(local ? "DATE-LOC" : "DATE-OBS");
	QDateTime	  taken = QDateTime::fromString(text.left(19), Qt::ISODate);
	if(taken.isValid() && (taken.date().year() > 1800)) {
		if(text.size() < 19) {
			result.taken = taken.toString("yyyy-MM-ddTHH:mm:ss");		// only a day
		} else {
			if(!local && !header.value("ORIGIN").startsWith("DWARF", Qt::CaseInsensitive) && !telescope.startsWith("DWARF", Qt::CaseInsensitive)) {
				taken = QDateTime(taken.date(), taken.time(), QTimeZone::UTC).toLocalTime();
			}
			result.taken = taken.toString("yyyy-MM-ddTHH:mm:ss");
		}
	}
}

namespace {

struct Picture {
	qint64 start	= 0;		// in the file
	int	   bits		= 0;		// negative: floating point
	qint64 width	= 0;
	qint64 height	= 0;
	int	   planes	= 1;		// 3: red, green, blue
	double zero		= 0.0;
	double scale	= 1.0;
	std::optional<qint64> blank;	// stands for nothing
	QByteArray pattern;				// colours of the sensor, "RGGB"

	int bytes() const { return std::abs(bits) / 8; }
};

}

static float valueAt(const char *data, const Picture &picture)
{
	qint64 raw = 0;

	switch(picture.bits) {
		case 8:	  raw = static_cast<uchar>(*data);		break;
		case 16:  raw = qFromBigEndian<qint16>(data);	break;
		case 32:  raw = qFromBigEndian<qint32>(data);	break;
		case 64:  raw = qFromBigEndian<qint64>(data);	break;
		case -32: return static_cast<float>(qFromBigEndian<float>(data) * picture.scale + picture.zero);
		default:  return static_cast<float>(qFromBigEndian<double>(data) * picture.scale + picture.zero);
	}
	if(picture.blank && (raw == *picture.blank)) return std::numeric_limits<float>::quiet_NaN();
	return static_cast<float>(static_cast<double>(raw) * picture.scale + picture.zero);
}

static float quantile(std::vector<float> &values, double part)
{
	const auto at = values.begin() + static_cast<std::ptrdiff_t>(part * static_cast<double>(values.size() - 1));

	std::nth_element(values.begin(), at, values.end());
	return *at;
}

// Moves "middle" to "target" and keeps black and white
static double balance(double middle, double target)
{
	return middle * (target - 1.0) / (2.0 * middle * target - target - middle);
}

static double transfer(double x, double balance)
{
	if(x <= 0.0) return 0.0;
	if(x >= 1.0) return 1.0;
	return (balance - 1.0) * x / ((2.0 * balance - 1.0) * x - balance);
}

// A sensor sees green much better. How much stronger the other colours have to become, so
// that most stars are white: what they have more than the sky, compared with green.
static std::array<double, 3> whiteBalance(const std::vector<float> (&planes)[3], const std::array<double, 3> &sky, const std::array<double, 3> &noise, const std::array<double, 3> &white)
{
	std::array<double, 3> result = {1.0, 1.0, 1.0};
	std::vector<float>	  ratios[3];

	for(size_t i = 0; i < planes[1].size(); i++) {
		double more[3];
		bool   star = true;
		for(int c = 0; c < 3; c++) {
			const double value = planes[c][i];
			more[c] = value - sky[c];
			star	= star && std::isfinite(value) && (more[c] > 8.0 * noise[c]) && (more[c] > 0.0) && (more[c] < 0.8 * (white[c] - sky[c]));
		}
		if(!star) continue;
		for(int c = 0; c < 3; c += 2) ratios[c].push_back(static_cast<float>(more[1] / more[c]));
	}
	if(ratios[0].size() < 20) return result;
	for(int c = 0; c < 3; c += 2) result[c] = qBound(0.5, static_cast<double>(quantile(ratios[c], 0.5)), 4.0);
	return result;
}

// The sky becomes dark grey and what is only a little brighter shows. Each colour alone,
// so that the sky has none. The moon, the sun or a finished picture are bright as they are.
static QImage stretched(const std::vector<float> (&planes)[3], int channels, int width, int height, int bits)
{
	struct Curve {
		double black = 0.0, white = 1.0, middle = 0.5;
	};
	Curve  curves[3];
	double lowest = std::numeric_limits<double>::max(), highest = std::numeric_limits<double>::lowest(), typical = 0.0, bright = 0.0;
	std::array<double, 3> medians{}, noises{}, whites{};

	for(int c = 0; c < channels; c++) {
		std::vector<float> values;		// the few brightest are stars, even if there are hardly any
		values.reserve(planes[c].size());
		for(const float value : planes[c]) if(std::isfinite(value)) values.push_back(value);
		if(values.empty()) return QImage();
		const double median = quantile(values, 0.5), white = quantile(values, 0.99999), least = quantile(values, 0.001);
		std::vector<float> distances = values;
		for(float &value : distances) value = static_cast<float>(std::abs(value - median));
		const double noise = quantile(distances, 0.5) * 1.4826;
		Curve		&curve = curves[c];
		medians[c]		   = median;
		noises[c]		   = noise;
		whites[c]		   = white;
		curve.black		   = qMax(least, median - 2.8 * noise);
		curve.white		   = white;
		if(!(curve.white > curve.black)) curve.white = curve.black + 1.0;
		const double range = curve.white - curve.black;
		curve.middle	   = (median - curve.black) / range;
		const double limit = curve.black + 0.25 * range;
		bright	= qMax(bright, static_cast<double>(std::count_if(values.cbegin(), values.cend(), [limit](float value) { return value > limit; })) / static_cast<double>(values.size()));
		lowest	= qMin(lowest, least);
		highest = qMax(highest, white);
		typical = qMax(typical, median);
	}

	// stars are few
	const bool faint = (bright < 0.05);
	if(!(highest > lowest)) highest = lowest + 1.0;
	// 8 bits are made for a screen, and so is what is not dark on the whole
	const bool linear = !faint && (bits != 8) && ((typical - lowest) / (highest - lowest) < 0.2);

	QImage image(width, height, QImage::Format_RGB32);
	if(image.isNull()) return image;
	if(faint && (channels == 3)) {
		const std::array<double, 3> gains = whiteBalance(planes, medians, noises, whites);
		double						range = 0.0;
		for(int c = 0; c < 3; c++) range = qMax(range, (curves[c].white - curves[c].black) * gains[c]);
		for(int c = 0; c < 3; c++) {
			curves[c].white	 = curves[c].black + range / gains[c];
			curves[c].middle = (medians[c] - curves[c].black) / (range / gains[c]);
		}
	}
	const double		  sky = 0.15;
	std::array<double, 3> balances{};
	for(int c = 0; c < channels; c++) balances[c] = balance(qBound(0.00001, curves[c].middle, 0.9), sky);
	for(int y = 0; y < height; y++) {
		QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
		for(int x = 0; x < width; x++) {
			int colour[3] = {0, 0, 0};
			for(int c = 0; c < channels; c++) {
				const double value = planes[c][static_cast<size_t>(y) * width + x];
				if(!std::isfinite(value)) continue;
				double shown = 0.0;
				if(faint) {
					shown = (value - curves[c].black) / (curves[c].white - curves[c].black);
					shown = (curves[c].middle < sky) ? transfer(shown, balances[c]) : qBound(0.0, shown, 1.0);
				} else {
					shown = qBound(0.0, (value - lowest) / (highest - lowest), 1.0);
					if(linear) shown = std::pow(shown, 1.0 / 2.2);
				}
				colour[c] = qRound(shown * 255.0);
			}
			line[x] = (channels == 1) ? qRgb(colour[0], colour[0], colour[0]) : qRgb(colour[0], colour[1], colour[2]);
		}
	}
	return image;
}

// Several values become one while it is read: that needs little memory, takes away noise,
// and of a sensor with colours there is no need to guess the ones between
static QImage develop(const QByteArray &data, const Picture &picture, int side, const StopFunction &stop)
{
	const bool	 mosaic	  = !picture.pattern.isEmpty() && (picture.width > 1) && (picture.height > 1);
	const int	 channels = (mosaic || (picture.planes == 3)) ? 3 : 1;
	qint64		 step	  = qMax<qint64>(1, qMax(picture.width, picture.height) / qMax(side, 1));
	if(mosaic) step = qMax<qint64>(2, step / 2 * 2);
	const int	 width = static_cast<int>(qMax<qint64>(1, picture.width / step)), height = static_cast<int>(qMax<qint64>(1, picture.height / step));
	const size_t size  = static_cast<size_t>(width) * height;

	std::vector<float> planes[3];
	std::vector<int>   counts;
	const auto finish = [&](int c) {
		for(size_t i = 0; i < size; i++) planes[c][i] = (counts[c * size + i] > 0) ? planes[c][i] / static_cast<float>(counts[c * size + i]) : std::numeric_limits<float>::quiet_NaN();
	};
	for(int c = 0; c < channels; c++) planes[c].assign(size, 0.0F);
	counts.assign(size * channels, 0);

	int colours[2][2] = {};
	for(int i = 0; mosaic && (i < 4); i++) colours[i / 2][i % 2] = (picture.pattern.at(i) == 'R') ? 0 : (picture.pattern.at(i) == 'G') ? 1 : 2;

	const int bytes = picture.bytes();
	for(int plane = 0; plane < picture.planes; plane++) {
		for(qint64 y = 0; y < qMin(picture.height, height * step); y++) {
			if(((y % 64) == 0) && stop()) return QImage();
			const char	*line = data.constData() + picture.start + (plane * picture.height + y) * picture.width * bytes;
			const size_t row  = static_cast<size_t>(y / step) * width;
			for(qint64 x = 0; x < qMin(picture.width, width * step); x++) {
				const float value = valueAt(line + x * bytes, picture);
				if(!std::isfinite(value)) continue;
				const int	 c	= mosaic ? colours[y % 2][x % 2] : plane;
				const size_t at = row + static_cast<size_t>(x / step);
				planes[c][at] += value;
				counts[c * size + at]++;
			}
		}
	}
	for(int c = 0; c < channels; c++) finish(c);
	return stretched(planes, channels, width, height, picture.bits);
}

// false if there is none here; "size" is what follows the header
static bool findPicture(const Header &header, bool first, qint64 start, Picture &picture, qint64 &size, bool &damaged)
{
	const int bits = static_cast<int>(whole(header, "BITPIX", 0));
	const int axes = static_cast<int>(whole(header, "NAXIS", 0));

	size	= 0;
	damaged = ((bits != 8) && (bits != 16) && (bits != 32) && (bits != 64) && (bits != -32) && (bits != -64)) || (axes < 0) || (axes > 999);
	if(damaged) return false;
	if(axes == 0) return false;

	qint64 count = 1;
	for(int i = 1; i <= axes; i++) {
		const qint64 length = whole(header, QString("NAXIS%1").arg(i), -1);
		if((length < 0) || ((length > 0) && (count > std::numeric_limits<qint64>::max() / 16 / length))) {
			damaged = true;
			return false;
		}
		count *= length;
	}
	const qint64 more = first ? 0 : whole(header, "PCOUNT", 0), groups = first ? 1 : whole(header, "GCOUNT", 1);
	if((more < 0) || (groups < 1) || (groups > 1000000) || (more > std::numeric_limits<qint64>::max() / 16 - count) || (count + more > std::numeric_limits<qint64>::max() / 16 / groups)) {
		damaged = true;
		return false;
	}
	size = (count + more) * groups * (std::abs(bits) / 8);
	if((!first && (header.value("XTENSION") != "IMAGE")) || (axes < 2) || (count == 0)) return false;

	picture.start  = start;
	picture.bits   = bits;
	picture.width  = whole(header, "NAXIS1", 0);
	picture.height = whole(header, "NAXIS2", 0);
	picture.planes = ((axes >= 3) && (whole(header, "NAXIS3", 1) == 3)) ? 3 : 1;
	if((picture.width > MaxSide) || (picture.height > MaxSide)) {
		damaged = true;
		return false;
	}
	picture.zero  = number(header, "BZERO").value_or(0.0);
	picture.scale = number(header, "BSCALE").value_or(1.0);
	if((bits > 0) && header.contains("BLANK")) picture.blank = whole(header, "BLANK", 0);

	// some still name the pattern of the sensor when the picture has all colours long since
	const QByteArray pattern = header.value(header.contains("BAYERPAT") ? "BAYERPAT" : "COLORTYP").toUpper().toLatin1();
	picture.pattern.clear();
	if((axes == 2) && ((pattern == "RGGB") || (pattern == "BGGR") || (pattern == "GRBG") || (pattern == "GBRG"))) {
		const int right = static_cast<int>(whole(header, "XBAYROFF", 0) & 1), down = static_cast<int>(whole(header, "YBAYROFF", 0) & 1);
		for(int i = 0; i < 4; i++) picture.pattern += pattern.at(((i / 2 + down) % 2) * 2 + (i % 2 + right) % 2);
	}
	return true;
}

QImage FitsReader::read(const QByteArray &data, MediaResult &result, const MediaSettings &settings, const StopFunction &stop)
{
	Header header, main;
	qint64 position = 0;

	for(int part = 0; (part < MostParts) && (position < data.size()) && !stop(); part++) {
		if(!readHeader(data, position, header)) break;
		if(part == 0) {
			main = header;
			readDetails(main, result);
		}

		Picture picture;
		qint64	size	= 0;
		bool	damaged = false;
		if(findPicture(header, part == 0, position, picture, size, damaged)) {
			if(part > 0) {		// what it does not say itself
				for(auto it = main.cbegin(); it != main.cend(); ++it) if(!header.contains(it.key())) header.insert(it.key(), it.value());
				readDetails(header, result);
			}
			result.width  = static_cast<int>(picture.width);
			result.height = static_cast<int>(picture.height);
			if(picture.width * picture.height > (data.size() - picture.start) / picture.bytes() / picture.planes) {
				result.error = QCoreApplication::translate("MediaReader", "The end of the file is missing");
				return QImage();
			}
			return develop(data, picture, qMax(settings.previewSize, settings.thumbSize), stop);
		}
		if(damaged) break;
		if(header.value("ZIMAGE") == "T") {
			result.error = QCoreApplication::translate("MediaReader", "Compressed FITS files cannot be shown yet");
			return QImage();
		}
		if(size > data.size() - position) break;
		position += (size + Block - 1) / Block * Block;
	}
	if(result.error.isEmpty() && !stop()) result.error = QCoreApplication::translate("MediaReader", "There is no picture in this file that can be shown");
	return QImage();
}
