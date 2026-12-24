// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "photometadata.h"

#include <exiv2/exiv2.hpp>

#include <QDateTime>

#include <cmath>

static QString text(const Exiv2::ExifData &exif, const char *key)
{
	const auto it = exif.findKey(Exiv2::ExifKey(key));

	return (it == exif.end()) ? QString() : QString::fromStdString(it->toString()).remove(QChar(0)).simplified();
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
	} catch(const std::exception &) {
		// not every format has metadata
	}
}
