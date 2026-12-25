// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "photometadata.h"

#include <exiv2/exiv2.hpp>

#include <QDateTime>
#include <QStringDecoder>

#include <algorithm>
#include <cmath>

static QString text(const Exiv2::ExifData &exif, const char *key)
{
	const auto it = exif.findKey(Exiv2::ExifKey(key));

	if(it == exif.end()) return QString();
	// meant to be ASCII, but nobody keeps to that
	const std::string value = it->toString();
	QStringDecoder	  decoder(QStringDecoder::Utf8);
	QString			  result = decoder(QByteArrayView(value.data(), static_cast<qsizetype>(value.size())));
	if(decoder.hasError()) result = QString::fromLatin1(value.data(), static_cast<qsizetype>(value.size()));
	return result.remove(QChar(0)).simplified();
}

static std::optional<double> number(const Exiv2::ExifData &exif, const char *key)
{
	const auto it = exif.findKey(Exiv2::ExifKey(key));
	if((it == exif.end()) || (it->count() < 1)) return std::nullopt;

	const Exiv2::Rational value = it->toRational(0);
	if(value.second == 0) return std::nullopt;
	return static_cast<double>(value.first) / value.second;
}

// How the photo was taken, and what people wrote into it
static void readMore(const Exiv2::ExifData &exif, MediaResult &result)
{
	QString lens = text(exif, "Exif.Photo.LensModel");
	if(lens.isEmpty()) {
		const auto known = Exiv2::lensName(exif);
		if(known != exif.end()) lens = QString::fromStdString(known->print(&exif)).simplified();
		// a number that Exiv2 does not know, or "n/a"
		if(lens.startsWith('(') || (lens.size() < 4) || std::all_of(lens.cbegin(), lens.cend(), [](QChar c) { return !c.isLetter(); })) lens.clear();
	}
	if(std::any_of(lens.cbegin(), lens.cend(), [](QChar c) { return c.isLetterOrNumber(); })) result.set("lens", lens);

	std::optional<double> aperture = number(exif, "Exif.Photo.FNumber");
	if(!aperture) {
		aperture = number(exif, "Exif.Photo.ApertureValue");
		if(aperture) aperture = std::pow(2.0, *aperture / 2.0);
	}
	result.set("aperture", PhotoMetadata::aperture(aperture.value_or(0.0)));
	result.set("exposure", PhotoMetadata::exposure(number(exif, "Exif.Photo.ExposureTime").value_or(0.0)));

	const auto speed = Exiv2::isoSpeed(exif);
	if((speed != exif.end()) && (speed->count() > 0) && (speed->toInt64() > 0)) result.set("iso", QString::number(speed->toInt64()));

	result.set("focal", PhotoMetadata::focal(number(exif, "Exif.Photo.FocalLength").value_or(0.0)));
	result.set("focal35", PhotoMetadata::focal(number(exif, "Exif.Photo.FocalLengthIn35mmFilm").value_or(0.0)));

	const double bias = number(exif, "Exif.Photo.ExposureBiasValue").value_or(0.0);
	if((qAbs(bias) >= 0.05) && (qAbs(bias) < 20.0)) result.set("bias", QString::number(bias, 'f', 1));
	const auto flash = exif.findKey(Exiv2::ExifKey("Exif.Photo.Flash"));
	if((flash != exif.end()) && (flash->count() > 0)) result.set("flash", (flash->toInt64() & 1) ? "1" : "0");

	result.set("photographer", text(exif, "Exif.Image.Artist"));
	result.set("copyright", text(exif, "Exif.Image.Copyright"));
	// some cameras write their own name there
	const QString description = text(exif, "Exif.Image.ImageDescription");
	if(!description.contains("DIGITAL CAMERA") && (description != "SONY DSC")) result.set("description", description);
	const auto comment = exif.findKey(Exiv2::ExifKey("Exif.Photo.UserComment"));
	if(comment != exif.end()) {
		const auto *value = dynamic_cast<const Exiv2::CommentValue *>(&comment->value());
		const QString said = (value == nullptr) ? QString() : QString::fromStdString(value->comment()).remove(QChar(0)).simplified();
		if(!said.contains(QChar::ReplacementCharacter)) result.set("comment", said);
	}
	result.set("software", text(exif, "Exif.Image.Software"));
}

QString PhotoMetadata::aperture(double value)
{
	return ((value > 0.1) && (value < 1000.0)) ? QString::number(value, 'g', (value < 10.0) ? 2 : 3) : QString();
}

// "1/250", "2.5"
QString PhotoMetadata::exposure(double seconds)
{
	if(!std::isfinite(seconds) || (seconds < 0.000001) || (seconds > 1000000.0)) return QString();
	return (seconds < 0.29) ? "1/" + QString::number(qRound64(1.0 / seconds)) : QString::number(qRound64(seconds * 10.0) / 10.0);
}

QString PhotoMetadata::focal(double value)
{
	return ((value >= 0.1) && (value < 100000.0)) ? QString::number(qRound64(value * 10.0) / 10.0) : QString();
}

// degrees, minutes, seconds
static std::optional<double> coordinate(const Exiv2::ExifData &exif, const char *key, const char *refKey, char negative, double limit)
{
	const auto it = exif.findKey(Exiv2::ExifKey(key));
	if((it == exif.end()) || (it->count() < 1)) return std::nullopt;

	double value = 0.0, unit = 1.0;
	for(size_t i = 0; i < qMin<size_t>(it->count(), 3); i++, unit *= 60.0) {
		const Exiv2::Rational part = it->toRational(i);
		if(part.second == 0) {
			if(i == 0) return std::nullopt;
			continue;
		}
		value += static_cast<double>(part.first) / part.second / unit;
	}
	if(!std::isfinite(value) || (value < 0.0) || (value > limit)) return std::nullopt;

	return text(exif, refKey).startsWith(negative, Qt::CaseInsensitive) ? -value : value;
}

void PhotoMetadata::read(const QByteArray &data, MediaResult &result, QByteArray *thumb, int *orientation)
{
	static const bool quiet = [] { Exiv2::LogMsg::setLevel(Exiv2::LogMsg::mute); return true; }();
	Q_UNUSED(quiet)

	try {
		const auto image = Exiv2::ImageFactory::open(reinterpret_cast<const Exiv2::byte *>(data.constData()), static_cast<size_t>(data.size()));
		try {
			image->readMetadata();
		} catch(const std::exception &) {
			// what came before the damage, or before the end of the part that was read
		}
		const Exiv2::ExifData &exif = image->exifData();
		if(exif.empty()) return;

		if(thumb != nullptr) {
			const Exiv2::DataBuf small = Exiv2::ExifThumbC(exif).copy();
			*thumb = QByteArray(reinterpret_cast<const char *>(small.c_data()), static_cast<qsizetype>(small.size()));
		}
		if(orientation != nullptr) {
			const auto turned = exif.findKey(Exiv2::ExifKey("Exif.Image.Orientation"));
			if((turned != exif.end()) && (turned->count() > 0)) *orientation = static_cast<int>(turned->toInt64());
		}

		// not Exif.Image.DateTime: that is when a program last changed the file
		for(const char *key : {"Exif.Photo.DateTimeOriginal", "Exif.Image.DateTimeOriginal", "Exif.Photo.DateTimeDigitized"}) {
			// date and time apart: as local time 2:30 may not exist on some days
			const QString value = text(exif, key);
			const QDate	  date	= QDate::fromString(value.left(10), "yyyy:MM:dd");
			const QTime	  time	= QTime::fromString(value.mid(11, 8), "HH:mm:ss");
			if(date.isValid() && time.isValid() && (date.year() > 1800)) {
				result.taken = date.toString(Qt::ISODate) + 'T' + time.toString(Qt::ISODate);
				break;
			}
		}

		// "NIKON CORPORATION" + "NIKON D70" -> "NIKON D70"
		const QString make	= text(exif, "Exif.Image.Make");
		const QString model = text(exif, "Exif.Image.Model");
		if(!model.isEmpty() || !make.isEmpty()) result.camera = (model.isEmpty() || !model.startsWith(make.section(' ', 0, 0), Qt::CaseInsensitive)) ? (make + ' ' + model).trimmed() : model;

		const auto latitude	 = coordinate(exif, "Exif.GPSInfo.GPSLatitude", "Exif.GPSInfo.GPSLatitudeRef", 'S', 90.0);
		const auto longitude = coordinate(exif, "Exif.GPSInfo.GPSLongitude", "Exif.GPSInfo.GPSLongitudeRef", 'W', 180.0);
		// 0, 0 is what devices write that do not know where they are
		if(latitude && longitude && ((*latitude != 0.0) || (*longitude != 0.0))) {
			result.latitude	 = latitude;
			result.longitude = longitude;
		}
		readMore(exif, result);
	} catch(const std::exception &) {
		// not every format has metadata
	}
}
