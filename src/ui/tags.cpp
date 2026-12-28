// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "tags.h"

#include "appsettings.h"
#include "filmtitle.h"

#include <QHash>
#include <QLocale>
#include <QRegularExpression>

#include <algorithm>
#include <atomic>

static QString key(const Tag &tag)
{
	static const char *groups[] = {"type", "codec", "resolution", "audio", "version"};

	return QString("%1-%2").arg(groups[tag.group], tag.text);
}

// The chosen colours, read once: painting asks for them all the time
static QHash<QString, QColor> &customColors()
{
	static QHash<QString, QColor> colors = [] {
		QHash<QString, QColor> result;
		AppSettings			   settings;
		settings.beginGroup("tagColors");
		const QStringList names = settings.childKeys();
		for(const QString &name : names) {
			const QColor color(settings.value(name).toString());
			if(color.isValid()) result.insert(name, color);
		}
		return result;
	}();

	return colors;
}

QString Tags::typeName(const QString &fileName)
{
	static const QHash<QString, QString> same = {{"JPEG", "JPG"}, {"JPE", "JPG"}, {"JFIF", "JPG"}, {"TIF", "TIFF"}, {"MPEG", "MPG"}, {"HEIF", "HEIC"}, {"HIF", "HEIC"}, {"MTS", "M2TS"}, {"AIF", "AIFF"}};
	const QString						 name = FileType::suffix(fileName).toUpper();

	return same.value(name, name);
}

QString Tags::codecName(const QString &codec)
{
	static const QHash<QString, QString> names = {
		{"h264", "H.264"}, {"hevc", "H.265"}, {"vvc", "H.266"}, {"h263", "H.263"}, {"h261", "H.261"}, {"av1", "AV1"},
		{"mpeg1video", "MPEG-1"}, {"mpeg2video", "MPEG-2"}, {"mpeg4", "MPEG-4"},
		{"msmpeg4v1", "MS MPEG-4"}, {"msmpeg4v2", "MS MPEG-4"}, {"msmpeg4v3", "DivX 3"},
		{"wmv1", "WMV 7"}, {"wmv2", "WMV 8"}, {"wmv3", "WMV 9"}, {"vc1", "VC-1"},
		{"mjpeg", "MJPEG"}, {"theora", "Theora"}, {"prores", "ProRes"}, {"dvvideo", "DV"}, {"flv1", "Sorenson"}, {"svq1", "Sorenson"}, {"svq3", "Sorenson"},
		{"rv10", "RealVideo"}, {"rv20", "RealVideo"}, {"rv30", "RealVideo"}, {"rv40", "RealVideo"},
		{"jpeg", "JPG"}, {"truetype", "TrueType"}, {"opentype", "OpenType"}, {"iff_ilbm", "IFF"}, {"8svx_fib", "8SVX"}, {"8svx_exp", "8SVX"}
	};

	return names.value(codec, codec.toUpper());
}

// Films are often cut at the top and bottom or at the sides, so one side is
// enough to reach a class
QString Tags::resolutionName(int width, int height)
{
	const int longer = qMax(width, height), shorter = qMin(width, height);

	if(shorter <= 0) return QString();
	if((longer >= 7000) || (shorter >= 4000)) return "8K";
	if((longer >= 3200) || (shorter >= 2000)) return "4K";
	if((longer >= 2300) || (shorter >= 1300)) return "1440p";
	if((longer >= 1700) || (shorter >= 1000)) return "1080p";
	if((longer >= 1200) || (shorter >= 700))  return "720p";
	return "SD";
}

QString Tags::audioName(const QString &codec)
{
	static const QHash<QString, QString> names = {
		{"eac3", "E-AC3"}, {"truehd", "TrueHD"}, {"opus", "Opus"}, {"vorbis", "Vorbis"}, {"speex", "Speex"},
		{"wmav1", "WMA"}, {"wmav2", "WMA"}, {"wmapro", "WMA Pro"}, {"wmalossless", "WMA Lossless"}, {"wmavoice", "WMA Voice"},
		{"amr_nb", "AMR"}, {"amr_wb", "AMR"}, {"cook", "RealAudio"}, {"sipr", "RealAudio"}, {"ra_144", "RealAudio"}, {"ra_288", "RealAudio"}, {"ralf", "RealAudio"}
	};

	if(codec.startsWith("pcm_"))   return "PCM";
	if(codec.startsWith("adpcm_")) return "ADPCM";
	return names.value(codec, codec.toUpper());
}

const QList<Tags::Language> &Tags::languages()
{
	// two letters, both codes with three, and what people type
	static const QList<Language> list = {
		{"de", "Deutsch", {"de", "deu", "ger", "german", "deutsch"}},
		{"en", "English", {"en", "eng", "english"}},
		{"fr", "Français", {"fr", "fra", "fre", "french", "français"}},
		{"it", "Italiano", {"it", "ita", "italian", "italiano"}},
		{"es", "Español", {"es", "spa", "spanish", "español"}},
		{"pt", "Português", {"pt", "por", "portuguese", "português"}},
		{"nl", "Nederlands", {"nl", "nld", "dut", "dutch", "nederlands"}},
		{"da", "Dansk", {"da", "dan", "danish", "dansk"}},
		{"sv", "Svenska", {"sv", "swe", "swedish", "svenska"}},
		{"no", "Norsk", {"no", "nor", "nb", "nob", "nn", "nno", "norwegian", "norsk"}},
		{"fi", "Suomi", {"fi", "fin", "finnish", "suomi"}},
		{"pl", "Polski", {"pl", "pol", "polish", "polski"}},
		{"cs", "Čeština", {"cs", "ces", "cze", "czech", "čeština"}},
		{"hu", "Magyar", {"hu", "hun", "hungarian", "magyar"}},
		{"tr", "Türkçe", {"tr", "tur", "turkish", "türkçe"}},
		{"ru", "Русский", {"ru", "rus", "russian", "русский"}},
		{"ja", "日本語", {"ja", "jpn", "japanese", "日本語"}},
		{"ko", "한국어", {"ko", "kor", "korean", "한국어"}},
		{"zh", "中文", {"zh", "zho", "chi", "chinese", "中文"}}
	};

	return list;
}

static int languageIndex(const QString &code)
{
	const QList<Tags::Language> &list  = Tags::languages();
	const auto					 found = std::find_if(list.cbegin(), list.cend(), [&code](const Tags::Language &language) { return language.tags.contains(code); });		// a Norwegian system says "nb" or "nn"

	return (found == list.cend()) ? -1 : static_cast<int>(found - list.cbegin());
}

// The place in languages(), -1: the first track. Without a choice that of the system.
static std::atomic<int> &chosenLanguage()
{
	static std::atomic<int> index = languageIndex(AppSettings().value("audioLanguage", QLocale::system().name().section('_', 0, 0)).toString());

	return index;
}

QString Tags::audioLanguage()
{
	const int index = chosenLanguage();

	return (index < 0) ? QString() : languages().at(index).code;
}

void Tags::setAudioLanguage(const QString &code)
{
	chosenLanguage() = languageIndex(code);
	AppSettings().setValue("audioLanguage", code.isEmpty() ? QString("first") : code);
}

static bool speaks(const QString &track, int index)
{
	const QStringList words = track.split(' ', Qt::SkipEmptyParts).mid(1);

	return std::any_of(words.cbegin(), words.cend(), [index](const QString &word) { return Tags::languages().at(index).tags.contains(word.section('-', 0, 0), Qt::CaseInsensitive); });		// also "de-AT"
}

bool Tags::isForeign(const QString &tracks, const QString &language)
{
	static const QRegularExpression code("^(?!und|mul|mis|zxx)[a-z]{2,3}(?:-\\w+)?$", QRegularExpression::CaseInsensitiveOption);
	const int		  index = languageIndex(language);
	const QStringList list	= tracks.split(", ", Qt::SkipEmptyParts);

	return (index >= 0) && !list.isEmpty() && std::all_of(list.cbegin(), list.cend(), [index](const QString &track) { return code.match(track.section(' ', 1, 1)).hasMatch() && !speaks(track, index); });
}

static QString audioTrack(const QString &tracks, const QString &language)
{
	const int		  index = languageIndex(language);
	const QStringList list	= tracks.split(", ", Qt::SkipEmptyParts);

	for(const QString &track : list) if((index >= 0) && speaks(track, index)) return track;
	return list.isEmpty() ? QString() : list.constFirst();
}

QString Tags::audioCodec(const QString &tracks, const QString &language)
{
	return audioTrack(tracks, language).section(' ', 0, 0);
}

int Tags::audioRank(const QString &tracks, const QString &language)
{
	static const QHash<QString, int> ranks = {{"truehd", 6}, {"mlp", 6}, {"flac", 6}, {"alac", 6}, {"dts", 5}, {"eac3", 4}, {"ac3", 4}, {"aac", 3}, {"opus", 3}, {"mp3", 2}};
	static const QRegularExpression	 layout("(?:^| )(\\d+)(?:\\.(\\d+)(?:\\(\\w+\\))?| channels)$");		// "5.1(side)", "4 channels"

	const QString track = audioTrack(tracks, language);
	if(track.isEmpty()) return 0;
	const QString				  codec = track.section(' ', 0, 0);
	const QRegularExpressionMatch match = layout.match(track);
	const int channels = match.hasMatch() ? match.captured(1).toInt() + match.captured(2).toInt() : track.endsWith(" mono") ? 1 : track.endsWith(" stereo") ? 2 : 0;
	return (codec.startsWith("pcm_") ? 6 : ranks.value(codec, 1)) * 100 + qMin(channels, 99);
}

QList<Tag> Tags::of(const EntryModel::Item &item)
{
	QList<Tag> result;

	if(item.isFolder) {		// only of a series something is known
		if(!item.codec.isEmpty()) result << Tag{Tag::Codec, codecName(item.codec)};
		const QString resolution = resolutionName(item.width, item.height);
		if(!resolution.isEmpty()) result << Tag{Tag::Resolution, resolution};
		return result;
	}
	if(item.type == FileType::GT_UNKNOWN) return result;

	const QString type = typeName(item.name);		// one without an ending may be known by its content
	if(!type.isEmpty()) result << Tag{Tag::Type, type};
	if(!item.codec.isEmpty()) {
		const QString codec = codecName(item.codec);
		if(codec != type) result << Tag{Tag::Codec, codec};
	}
	if(item.type == FileType::GT_VIDEO) {
		const QString resolution = resolutionName(item.width, item.height);
		if(!resolution.isEmpty()) result << Tag{Tag::Resolution, resolution};
		const QString audio = audioName(audioCodec(item.audio, audioLanguage()));
		if(!audio.isEmpty()) result << Tag{Tag::Audio, audio};
	}

	return result;
}

static QList<Tag> versionTags(int marks)
{
	static const QHash<QString, QString> shorter = {{"Director's Cut", "DC"}, {"Special Edition", "Special"}, {"Line Dubbed", "LD"}};
	const QStringList					 names	 = FilmTitle::names(marks);
	QList<Tag>							 result;

	for(const QString &name : names) result << Tag{Tag::Version, shorter.value(name, name)};
	return result;
}

QList<Tag> Tags::versions(const EntryModel::Item &item)
{
	return ((item.type == FileType::GT_VIDEO) || item.isFolder) ? versionTags(item.marks) : QList<Tag>();
}

QList<Tag> Tags::common()
{
	QList<Tag> result;

	for(const char *name : {"MKV", "MP4", "AVI", "MOV", "WMV", "MPG", "VOB", "TS", "M2TS", "WEBM", "FLV", "JPG", "PNG", "GIF", "TIFF", "WEBP", "HEIC", "CR2", "NEF", "ARW", "DNG", "MP3", "FLAC", "PDF", "CBR", "CBZ"}) result << Tag{Tag::Type, name};
	for(const char *name : {"H.264", "H.265", "AV1", "VP9", "VP8", "MPEG-4", "DivX 3", "MPEG-2", "MPEG-1", "WMV 9", "VC-1", "MJPEG", "RAW"}) result << Tag{Tag::Codec, name};
	for(const char *name : {"SD", "720p", "1080p", "1440p", "4K", "8K"}) result << Tag{Tag::Resolution, name};
	for(const char *name : {"AC3", "E-AC3", "DTS", "TrueHD", "AAC", "MP3", "MP2", "FLAC", "Opus", "Vorbis", "PCM", "WMA"}) result << Tag{Tag::Audio, name};
	result << versionTags(~0);

	return result;
}

QColor Tags::defaultColor(const Tag &tag)
{
	static const QHash<QString, QColor> colors = {
		{"resolution-SD", QColor(QRgb(0x7a7f87))}, {"resolution-720p", QColor(QRgb(0xd08a1d))}, {"resolution-1080p", QColor(QRgb(0x1f8a5b))}, {"resolution-1440p", QColor(QRgb(0x17808f))}, {"resolution-4K", QColor(QRgb(0xb3362f))}, {"resolution-8K", QColor(QRgb(0x8c2f7d))},
		{"codec-H.264", QColor(QRgb(0x2f6fc0))}, {"codec-H.265", QColor(QRgb(0x5a4fc4))}, {"codec-AV1", QColor(QRgb(0x9242b5))}, {"codec-VP9", QColor(QRgb(0xb03f86))}, {"codec-VP8", QColor(QRgb(0xa85a80))},
		{"codec-MPEG-4", QColor(QRgb(0xb5651d))}, {"codec-DivX 3", QColor(QRgb(0xa0522d))}, {"codec-MPEG-2", QColor(QRgb(0x8a6d3b))}, {"codec-MPEG-1", QColor(QRgb(0x75685a))}, {"codec-RAW", QColor(QRgb(0x9c4a3c))},
		{"audio-AC3", QColor(QRgb(0x4a6a8a))}, {"audio-E-AC3", QColor(QRgb(0x2d7d8f))}, {"audio-DTS", QColor(QRgb(0xa8553a))}, {"audio-TrueHD", QColor(QRgb(0x7d4a94))}, {"audio-AAC", QColor(QRgb(0x4f7a4a))}, {"audio-MP3", QColor(QRgb(0x80703a))}, {"audio-FLAC", QColor(QRgb(0x94476a))},
		{"type-MKV", QColor(QRgb(0x3d5a80))}, {"type-MP4", QColor(QRgb(0x2a7f9e))}, {"type-AVI", QColor(QRgb(0x6b7a2f))}, {"type-MOV", QColor(QRgb(0x55677a))}, {"type-WMV", QColor(QRgb(0x4b6cb7))}, {"type-JPG", QColor(QRgb(0x3f7d4e))}, {"type-PNG", QColor(QRgb(0x2e8b8b))}, {"type-HEIC", QColor(QRgb(0x8a5a9e))}, {"type-PDF", QColor(QRgb(0xa8423a))}, {"type-CBR", QColor(QRgb(0x9a5b1f))}, {"type-CBZ", QColor(QRgb(0x2f7a72))}
	};
	const QString name	= key(tag);
	const auto	  found = colors.constFind(name);
	if(found != colors.constEnd()) return found.value();

	// all others get one of their own, always the same
	unsigned int sum = 7;
	for(const QChar c : name) sum = sum * 31 + c.unicode();
	return QColor::fromHsv(static_cast<int>(sum % 360), 130, 135);
}

QColor Tags::color(const Tag &tag)
{
	const auto found = customColors().constFind(key(tag));

	return (found != customColors().constEnd()) ? found.value() : defaultColor(tag);
}

Tags::Palette Tags::palette()
{
	return customColors();
}

QColor Tags::color(const Tag &tag, const Palette &palette)
{
	const auto found = palette.constFind(key(tag));

	return (found != palette.constEnd()) ? found.value() : defaultColor(tag);
}

bool Tags::isCustom(const Tag &tag)
{
	return customColors().contains(key(tag));
}

void Tags::setColor(const Tag &tag, const QColor &color)
{
	const QString name = key(tag);
	AppSettings	  settings;

	settings.beginGroup("tagColors");
	if(color.isValid()) {
		customColors().insert(name, color);
		settings.setValue(name, color.name());
	} else {
		customColors().remove(name);
		settings.remove(name);
	}
}

QColor Tags::textColor(const QColor &background)
{
	return (qGray(background.rgb()) > 150) ? Qt::black : Qt::white;
}
