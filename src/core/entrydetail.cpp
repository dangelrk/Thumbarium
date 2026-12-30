// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "entrydetail.h"

#include <QDataStream>
#include <QHash>
#include <QIODevice>
#include <QLocale>
#include <QSet>
#include <QVariant>

// In an encrypted catalog the personal details are in "sealed" instead of
// their own columns
static QByteArray context(DataBase::Id entry)
{
	return "detail/" + QByteArray::number(entry);
}

const char *EntryDetail::tableDefinition()
{
	return "CREATE TABLE Detail (entry INTEGER PRIMARY KEY REFERENCES Entry (id) ON DELETE CASCADE, codec TEXT, width INTEGER, height INTEGER, "
		   "duration INTEGER, framerate REAL, audio TEXT, subtitles TEXT, taken TEXT, camera TEXT, latitude REAL, longitude REAL, "
		   "pages INTEGER, pagewidth INTEGER, pageheight INTEGER, title TEXT, author TEXT, sealed BLOB, "
		   "album TEXT, bitrate INTEGER, info TEXT, cover INTEGER, coverkey BLOB, extra TEXT)";
}

const QStringList &EntryDetail::fields()
{
	static const QStringList names = {"title", "author", "artist", "album", "camera", "lens", "aperture", "exposure", "iso", "focal", "focal35", "bias", "flash", "gain", "frames", "temperature", "filter", "telescope", "frametype", "sky", "photographer", "description", "comment", "copyright", "software", "family", "style", "version", "designer", "manufacturer", "license", "glyphs", "fonts"};
	return names;
}

QString EntryDetail::fieldTitle(const QString &field)
{
	static const QHash<QString, const char *> titles = {
		{"title", QT_TR_NOOP("Title")}, {"author", QT_TR_NOOP("Author")}, {"artist", QT_TR_NOOP("Artist")}, {"album", QT_TR_NOOP("Album")}, {"camera", QT_TR_NOOP("Camera")},
		{"lens", QT_TR_NOOP("Lens")}, {"aperture", QT_TR_NOOP("Aperture")}, {"exposure", QT_TR_NOOP("Exposure time")}, {"iso", QT_TR_NOOP("ISO")},
		{"focal", QT_TR_NOOP("Focal length")}, {"focal35", QT_TR_NOOP("Focal length (35 mm film)")}, {"bias", QT_TR_NOOP("Exposure correction")}, {"flash", QT_TR_NOOP("Flash")},
		{"gain", QT_TR_NOOP("Gain")}, {"frames", QT_TR_NOOP("Stacked frames")}, {"temperature", QT_TR_NOOP("Temperature of the sensor")}, {"filter", QT_TR_NOOP("Filter")}, {"telescope", QT_TR_NOOP("Telescope")}, {"frametype", QT_TR_NOOP("Kind of picture")}, {"sky", QT_TR_NOOP("Position in the sky")},
		{"photographer", QT_TR_NOOP("Photographer")}, {"description", QT_TR_NOOP("Description")}, {"comment", QT_TR_NOOP("Comment")}, {"copyright", QT_TR_NOOP("Copyright")}, {"software", QT_TR_NOOP("Software")},
		{"family", QT_TR_NOOP("Font family")}, {"style", QT_TR_NOOP("Style")}, {"version", QT_TR_NOOP("Version")}, {"designer", QT_TR_NOOP("Designer")}, {"manufacturer", QT_TR_NOOP("Manufacturer")},
		{"license", QT_TR_NOOP("License")}, {"glyphs", QT_TR_NOOP("Characters")}, {"fonts", QT_TR_NOOP("Fonts in it")},
	};
	const char *text = titles.value(field);
	return (text == nullptr) ? field : tr(text);
}

QString EntryDetail::text(const QString &field, const QString &value)
{
	const QLocale locale;
	bool		  ok	 = false;
	const double  number = value.toDouble(&ok);
	const QString shown	 = ok ? locale.toString(number, 'g', 8) : value;

	if(field == "aperture") return "f/" + shown;
	if(field == "exposure") return shown + " s";
	if((field == "focal") || (field == "focal35")) return shown + " mm";
	if(field == "temperature") return shown + QString::fromUtf8(" \xc2\xb0""C");
	if(field == "bias") return ((number > 0.0) ? "+" : "") + shown + " EV";
	if(field == "flash") return (value == "1") ? tr("fired") : tr("did not fire");
	return value;
}

bool EntryDetail::isSearched(const QString &field)
{
	static const QSet<QString> numbers = {"aperture", "exposure", "iso", "focal", "focal35", "bias", "flash", "gain", "frames", "temperature", "glyphs", "fonts"};
	return !numbers.contains(field);
}

QString EntryDetail::shownName(const QString &name)
{
	return (name.startsWith('#') && fields().contains(name.mid(1))) ? fieldTitle(name.mid(1)) : name;
}

EntryMeta::Values EntryDetail::values(bool music) const
{
	QMap<QString, QString> all = extra;
	all["title"]					   = title;
	all[(music || !album.isEmpty()) ? "artist" : "author"] = author;
	all["album"]					   = album;
	all["camera"]					   = camera;

	EntryMeta::Values result;
	for(const QString &field : fields()) if(!all.value(field).isEmpty()) result << EntryMeta::Value{field, all.value(field)};
	return result;
}

// One line each: "lens=..."
static QString packed(const QMap<QString, QString> &extra)
{
	QStringList lines;

	for(auto it = extra.cbegin(); it != extra.cend(); ++it) lines << it.key() + '=' + it.value();
	return lines.join('\n');
}

static QMap<QString, QString> unpacked(const QString &text)
{
	QMap<QString, QString> result;

	const QStringList lines = text.split('\n', Qt::SkipEmptyParts);
	for(const QString &line : lines) result.insert(line.section('=', 0, 0), line.section('=', 1));
	return result;
}

QStringList EntryDetail::unpack(const QString &text)
{
	QStringList					 result;
	const QMap<QString, QString> extra = unpacked(text);

	for(auto it = extra.cbegin(); it != extra.cend(); ++it) if(isSearched(it.key())) result << it.value();
	return result;
}

bool EntryDetail::save(DataBase *db, DataBase::Id entry, const MediaResult &result, DataBase::Id cover)
{
	QSqlQuery query = db->newQuery();

	query.prepare("INSERT OR REPLACE INTO Detail (entry, codec, width, height, duration, framerate, audio, subtitles, taken, camera, latitude, longitude, pages, pagewidth, pageheight, title, author, sealed, album, info, bitrate, cover, coverkey, extra) "
				  "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
	query.addBindValue(entry);
	query.addBindValue(result.codec);
	query.addBindValue(result.width);
	query.addBindValue(result.height);
	query.addBindValue(result.durationMs);
	query.addBindValue(result.frameRate);
	query.addBindValue(result.audio);
	query.addBindValue(result.subtitles);
	query.addBindValue(result.taken);
	const QList<QVariant> personal = {result.camera, result.latitude ? QVariant(*result.latitude) : QVariant(), result.longitude ? QVariant(*result.longitude) : QVariant(), result.title, result.author, result.album, result.info, packed(result.extra)};
	const bool			  secret   = db->cipher().isActive();
	for(int i = 0; i < 3; i++) query.addBindValue(secret ? QVariant() : personal.at(i));
	query.addBindValue(result.pages);
	query.addBindValue(result.pageWidth);
	query.addBindValue(result.pageHeight);
	for(int i = 3; i < 5; i++) query.addBindValue(secret ? QVariant() : personal.at(i));

	QByteArray data;
	if(secret) {
		QDataStream stream(&data, QIODevice::WriteOnly);
		stream.setVersion(QDataStream::Qt_6_0);		// the same with every Qt
		stream << personal;
	}
	query.addBindValue(secret ? QVariant(db->cipher().seal(data, context(entry))) : QVariant());
	for(int i = 5; i < 7; i++) query.addBindValue(secret ? QVariant() : personal.at(i));
	query.addBindValue(result.bitRate);
	query.addBindValue((cover != 0) ? QVariant(cover) : QVariant());
	query.addBindValue(result.coverKey.isEmpty() ? QVariant() : QVariant(db->cipher().hash(result.coverKey)));

	query.addBindValue(secret ? QVariant() : personal.at(7));

	return query.exec();
}

static QList<QVariant> unsealed(const DataBase *db, DataBase::Id entry, const QByteArray &sealed)
{
	const QByteArray data = db->cipher().open(sealed, context(entry)).value_or(QByteArray());
	QDataStream		 stream(data);
	QList<QVariant>	 personal;

	stream.setVersion(QDataStream::Qt_6_0);
	stream >> personal;
	return personal;
}

QStringList EntryDetail::names(const DataBase *db, DataBase::Id entry, const QByteArray &sealed)
{
	const QList<QVariant> personal = unsealed(db, entry, sealed);
	QStringList			  result;

	for(int i : {3, 4, 5}) if(i < personal.size()) result << personal.at(i).toString();
	if(personal.size() > 7) result << unpack(personal.at(7).toString());
	return result;
}

bool EntryDetail::load(DataBase *db, DataBase::Id entry)
{
	QSqlQuery query = db->newQuery();

	*this = EntryDetail();
	query.prepare("SELECT codec, width, height, duration, framerate, audio, subtitles, taken, camera, latitude, longitude, pages, pagewidth, pageheight, title, author, sealed, album, info, bitrate, cover, extra FROM Detail WHERE entry = ?");
	query.addBindValue(entry);
	if(!query.exec() || !query.next()) return false;

	codec	   = query.value(0).toString();
	width	   = query.value(1).toInt();
	height	   = query.value(2).toInt();
	durationMs = query.value(3).toLongLong();
	frameRate  = query.value(4).toDouble();
	audio	   = query.value(5).toString();
	subtitles  = query.value(6).toString();
	taken	   = query.value(7).toString();
	camera	   = query.value(8).toString();
	if(!query.isNull(9))  latitude	= query.value(9).toDouble();
	if(!query.isNull(10)) longitude = query.value(10).toDouble();
	pages	   = query.value(11).toInt();
	pageWidth  = query.value(12).toInt();
	pageHeight = query.value(13).toInt();
	title	   = query.value(14).toString();
	author	   = query.value(15).toString();
	album	   = query.value(17).toString();
	info	   = query.value(18).toString();
	bitRate	   = query.value(19).toInt();
	cover	   = query.value(20).toLongLong();
	extra	   = unpacked(query.value(21).toString());

	if(db->cipher().isActive()) {
		const QList<QVariant> personal = unsealed(db, entry, query.value(16).toByteArray());
		if(personal.size() >= 5) {
			camera = personal.at(0).toString();
			if(personal.at(1).isValid()) latitude  = personal.at(1).toDouble();
			if(personal.at(2).isValid()) longitude = personal.at(2).toDouble();
			title  = personal.at(3).toString();
			author = personal.at(4).toString();
			if(personal.size() >= 8) {
				album = personal.at(5).toString();
				info  = personal.at(6).toString();
				extra = unpacked(personal.at(7).toString());
			}
		} else {
			damaged = true;
		}
	}

	return true;
}
