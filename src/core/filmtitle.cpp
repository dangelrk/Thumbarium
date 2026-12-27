// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "filmtitle.h"

#include <QDate>
#include <QHash>
#include <QList>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

static const QRegularExpression::PatternOptions Words = QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption;

// As a word of its own: "ger" is German, but not in "Jäger"
static QRegularExpression word(const QString &pattern, QRegularExpression::PatternOptions options = Words)
{
	return QRegularExpression("(?<![\\p{L}\\p{N}])(?:" + pattern + ")(?![\\p{L}\\p{N}])", options);
}

namespace {

struct MarkPattern {
	FilmTitle::Mark	   mark;
	const char		  *name;
	QRegularExpression pattern;
	bool			   behind;		// only behind a title: "Uncut Gems" and "DC League of ..." are films
	bool			   shouted = false;		// behind small letters, as it is all in capitals
};

struct Patterns {
	const QRegularExpression size		= word("\\d{3,4}x(2160|1080|720|576|480|360)");
	const QRegularExpression lines		= word("(2160|1080|720|576|480|360|240)[pi]");
	const QRegularExpression bareLines	= word("(?<=\\s)(1080|720)(?=\\s+[xh]26[45]|\\s*$)");		// "720 x265"
	const QRegularExpression ultra		= word("4k|uhd");
	const QRegularExpression audio		= word("e?ac3(?:ds?)?|dts(?:[ ._-]?hd)?|truehd|aac(?:2[ ._]?0)?|mp3|pcm|ddp?5[ ._]?1|dd\\+?|ddp?2[ ._]?0");
	const QRegularExpression codec		= word("(?:(?-i:web)[ ._-]+)?[xh][ ._]?26[45]|x256|hevc|avc|xvid|divx|av1|vp9");
	const QRegularExpression disc		= word("(?:cd|disc|disk)[ ._-]?(\\d{1,2})");
	const QRegularExpression noise		= word("dvd|pal|ntsc|blu[ ._-]?ray|bdremux|remux|web[ ._-]?dl|amazonhd|amzn|pcok|hulu|dsnp|nf|dtv|vhs|german|ger|deutsch|dl|dubbed|omu|eng|engl|english|subbed|complete|komplett"
											   "|usbd|bootleg|hk|ov|ai|fs|ws|regraded?|resized|delogo|upscaled?|hdr|sdr|10bit|8bit|5[ ._]1|2[ ._]0|repack|proper|(?-i:ANiME|WEB|CC|LB|OT|UT)");
	const QRegularExpression copy		= QRegularExpression("\\((?:kopie|copy)(?: \\d+)?\\)|[ -]*kopieren(?:\\(\\d+\\))?$", Words);		// made by the system
	const QRegularExpression site		= QRegularExpression("\\s*\\[[^\\[\\]]*\\]$");
	const QRegularExpression technical	= QRegularExpression("\\([^()]*?(?:fps|kbit|divx|xvid|h264|\\?)[^()]*\\)", Words);
	const QRegularExpression group		= QRegularExpression("-[A-Za-z0-9]{2,12}$");		// who made it
	const QRegularExpression empty		= QRegularExpression("[(\\[]\\s*[)\\]]");
	const QRegularExpression year		= QRegularExpression("(?<![0-9])\\(?((?:19|20)[0-9][0-9])\\)?(?![0-9])");
	const QRegularExpression separator	= QRegularExpression("\\s+[-\\x{2013}\\x{2014}:]\\s+|:\\s+");
	const QRegularExpression other		= QRegularExpression("[^\\p{L}\\p{N}\\p{M}]+", Words);
	const QRegularExpression episode	= QRegularExpression("^(?:s\\d{1,2} ?(?:e\\d{1,3} ?)+|\\d{1,2}x\\d{2,3}|(?:e|ep|episode|folge|t|title|track) ?\\d{1,3})$");
	const QRegularExpression number		= QRegularExpression("\\d+");
};

} // namespace

static const Patterns &patterns()
{
	static const Patterns result;
	return result;
}

// The longer ones first
static const QList<MarkPattern> &marked()
{
	static const QList<MarkPattern> result = {
		{FilmTitle::DirectorsCut, "Director's Cut", word("director[s'\\x{2019}]{0,2}[ ._-]?(?:cut|edition)|dc"), true},
		{FilmTitle::FinalCut, "Final Cut", word("final[ ._-]cut"), true},
		{FilmTitle::FanCut, "Fan Cut", word("fan[ ._-]?(?:cut|edit(?:ion)?)"), true},
		{FilmTitle::Extended, "Extended", word("extended(?:[ ._-]?(?:cut|edition|version))?|langfassung|(?-i:INTEGRAL)"), true},
		{FilmTitle::Uncut, "Uncut", word("(?:(?-i:FULL)[ ._-]+)?uncut(?:[ ._-]version)?|(?-i:UC)"), true},
		{FilmTitle::Unrated, "Unrated", word("unrated(?:[ ._-]?(?:cut|edition|version))?"), true},
		{FilmTitle::Uncensored, "Uncensored", word("uncensored"), true},
		{FilmTitle::Special, "Special Edition", word("special[ ._-]edition|(?-i:SPECIAL(?:[ ._-]CUT)?|SE)"), true},
		{FilmTitle::Theatrical, "Theatrical", word("kinofassung|(?-i:KF)|theatrical(?:[ ._-]?(?:cut|version))?"), true},
		{FilmTitle::Remastered, "Remastered", word("remastered|restored|rm"), true},
		{FilmTitle::Imax, "IMAX", word("imax"), true},
		{FilmTitle::OpenMatte, "Open Matte", word("open[ ._-]?matte|(?-i:OM)"), true},
		{FilmTitle::ThreeD, "3D", word("3dh?sbs|3dhou|3dou|3d|hsbs|hou"), false},
		// "JAPAN FASSUNG", "ACTION CUT", "BLACK EDITION" and whatever else there is
		{FilmTitle::Other, "Other version", word("RECUT|(?:\\p{Lu}{2,}[ ._-]+){1,3}(?:CUT|EDITION|VERSION|(?:ORIGINAL)?FASSUNG|MASTER|Fassung|Version)", QRegularExpression::UseUnicodePropertiesOption), true, true},
		{FilmTitle::Cut, "Cut", word("CUT", QRegularExpression::UseUnicodePropertiesOption), true},
		{FilmTitle::LineDubbed, "Line Dubbed", word("ld|line[ ._-]?dubbed|mic[ ._-]?dubbed"), true},
		{FilmTitle::Recorded, "TV/Rip", word("hdtv|(?:tv|dvd|bd|br|web|vhs|sat|hd|dtv|pdtv|ts|cam)?[ ._-]?rip"), true},
		{FilmTitle::Incomplete, "Incomplete", QRegularExpression("\\(?\\s*incomplete\\s*\\)?", Words), false}
	};
	return result;
}

// Takes it out and says whether it was there
static bool take(QString &text, const QRegularExpression &pattern)
{
	const qsizetype before = text.size();
	const bool		found  = text.contains(pattern);

	if(found) text.replace(pattern, " ");
	return found && (before > 0);
}

static QString audioCodec(const QString &name)
{
	const QString lower = name.toLower();

	if(lower.startsWith("dts")) return "dts";
	if(lower.startsWith("aac")) return "aac";
	if((lower == "truehd") || (lower == "mp3") || (lower == "pcm")) return lower;
	return "ac3";
}

static QString videoCodec(const QString &name)
{
	const QString lower = name.toLower();

	if(lower.endsWith("265") || (lower == "hevc") || (lower == "x256")) return "hevc";		// a common typing error
	if(lower.endsWith("264") || (lower == "avc")) return "h264";
	return ((lower == "av1") || (lower == "vp9")) ? lower : QString("mpeg4");
}

// "Kin 2018" is "Kin", but "1984" and "2001 Maniacs" have no year
static int takeYear(QString &title)
{
	QList<QRegularExpressionMatch> found;
	const int					   latest = QDate::currentDate().year() + 1;

	for(auto it = patterns().year.globalMatch(title); it.hasNext();) found.prepend(it.next());
	for(const QRegularExpressionMatch &match : std::as_const(found)) {
		const int year = match.captured(1).toInt();
		QString	  before = title.left(match.capturedStart()).trimmed();
		while(before.endsWith('-') || before.endsWith('(') || before.endsWith(' ')) before.chop(1);
		const QString after = title.mid(match.capturedEnd()).trimmed();
		if((year > latest) || before.isEmpty()) continue;
		if(!after.isEmpty() && !match.captured().startsWith('(') && !after.startsWith('-')) continue;		// in the middle of a title
		title = (before + ' ' + after).simplified();
		return year;
	}
	return 0;
}

static QString normal(const QString &text)
{
	static const QHash<QString, QString> same = {{"and", "und"}, {"ii", "2"}, {"iii", "3"}, {"iv", "4"}, {"v", "5"}, {"vi", "6"}, {"vii", "7"}, {"viii", "8"}, {"ix", "9"}, {"x", "10"}};
	QString result = text.normalized(QString::NormalizationForm_C).toLower();

	for(const auto &pair : {std::pair<char16_t, const char *>(u'\u00e4', "ae"), {u'\u00f6', "oe"}, {u'\u00fc', "ue"}, {u'\u00df', "ss"}, {u'\u00f8', "oe"}, {u'\u00e6', "ae"}, {u'\u0153', "oe"}, {u'&', " und "}, {u'+', " und "}}) result.replace(QChar(pair.first), QLatin1String(pair.second));
	for(const char16_t c : {u'\'', u'\u2019', u'\u2018', u'\u00b4', u'`'}) result.remove(QChar(c));

	// other accents go, but a mark in Japanese makes another letter
	const QString parts = result.normalized(QString::NormalizationForm_KD);
	result.clear();
	bool latin = false;
	for(const QChar c : parts) {
		if(c.isMark() && latin) continue;
		latin = c.isMark() ? latin : (c.unicode() < 0x250);
		result += c;
	}

	QStringList words = result.replace(patterns().other, " ").split(' ', Qt::SkipEmptyParts);
	for(QString &part : words) {
		if(words.size() > 1) part = same.value(part, part);		// "X" alone is a film
		if((part.size() == 2) && part.startsWith('0') && part.at(1).isDigit()) part.remove(0, 1);
	}
	// the first of several is often written without its number
	static const QStringList counted = {"teil", "part", "pt", "vol", "volume", "kapitel", "chapter"};
	if((words.size() > 1) && (words.constLast() == "1") && !words.at(words.size() - 2).at(0).isDigit() && !counted.contains(words.at(words.size() - 2))) words.removeLast();
	return words.join(' ');
}

static QString keyOf(const QString &title)
{
	QStringList		  result;
	const QStringList parts = title.split(patterns().separator);

	for(const QString &part : parts) {
		const QString text = normal(part);
		if(!text.isEmpty()) result << text;
	}
	return result.join(' ');
}

FilmTitle FilmTitle::of(const QString &fileName)
{
	const Patterns &p	= patterns();
	const qsizetype dot = fileName.lastIndexOf('.');
	const QString	base = ((dot > 0) ? fileName.left(dot) : fileName).normalized(QString::NormalizationForm_C);
	FilmTitle		result;
	QString			text = base;

	const bool scene = text.contains('.') && !text.trimmed().contains(' ');		// "The.Film.German.1080p-WHO"
	text.replace('_', ' ');
	if(scene) text.replace('.', ' ');

	const auto remember = [&](const QRegularExpression &pattern) {
		const QRegularExpressionMatch match = pattern.match(text);
		if(match.hasMatch() && (result.lines == 0)) result.lines = match.captured(1).toInt();
		return take(text, pattern);
	};
	// the best of what is named
	for(auto it = p.audio.globalMatch(text); it.hasNext();) {
		static const QStringList order = {"", "pcm", "mp3", "aac", "ac3", "dts", "truehd"};
		const QString			 name  = audioCodec(it.next().captured());
		if(order.indexOf(name) > order.indexOf(result.audio)) result.audio = name;
	}
	for(auto it = p.codec.globalMatch(text); it.hasNext();) {
		const QString name = videoCodec(it.next().captured());
		if(result.codec.isEmpty() || (name == "hevc")) result.codec = name;
	}

	const bool sized = text.contains(p.size) || text.contains(p.lines) || text.contains(p.codec);
	if(sized) text.remove(p.site);
	take(text, p.copy);
	if(scene && sized) take(text, p.group);
	remember(p.size);
	remember(p.lines);
	remember(p.bareLines);
	if(take(text, p.ultra) && (result.lines == 0)) result.lines = 2160;
	take(text, p.technical);
	take(text, p.audio);
	take(text, p.codec);
	text  = text.simplified();
	for(const MarkPattern &one : marked()) {
		for(qsizetype from = 0; from < text.size();) {
			const QRegularExpressionMatch match = one.pattern.match(text, from);
			if(!match.hasMatch()) break;
			from = match.capturedEnd();
			if(one.behind && !std::any_of(text.cbegin(), text.cbegin() + match.capturedStart(), [&one](QChar c) { return one.shouted ? c.isLower() : c.isLetterOrNumber(); })) continue;
			result.marks |= one.mark;
			text.replace(match.capturedStart(), match.capturedLength(), " ");
			from = match.capturedStart();
		}
	}
	const QRegularExpressionMatch disc = p.disc.match(text);
	if(disc.hasMatch() && (disc.capturedStart() > 0)) {
		result.part = disc.captured(1).toInt();
		text.replace(disc.capturedStart(), disc.capturedLength(), " ");
	}
	take(text, p.noise);
	take(text, p.empty);

	const auto trimmed = [](QString title) {
		title = title.simplified();
		while(!title.isEmpty() && QString(" -.").contains(title.back())) title.chop(1);
		while(!title.isEmpty() && QString(" -.").contains(title.front())) title.remove(0, 1);
		return title;
	};
	text		 = trimmed(text);
	result.year	 = takeYear(text);
	result.title = trimmed(text);
	result.key	 = keyOf(result.title);
	if(result.key.isEmpty()) {		// a film may be called like that
		result.title = trimmed(base);
		result.key	 = keyOf(result.title);
	}
	if(result.key.contains(p.episode)) result.key.clear();		// says nothing about the series

	return result;
}

QStringList FilmTitle::names(int marks)
{
	QStringList result;

	for(const MarkPattern &one : marked()) if(marks & one.mark) result << QString::fromLatin1(one.name);
	return result;
}

int FilmTitle::searched(const QString &text)
{
	if((text.size() < 2) || (text.size() > 60)) return 0;
	for(const MarkPattern &one : marked()) if(text.compare(QLatin1String(one.name), Qt::CaseInsensitive) == 0) return one.mark;
	// abbreviations are found in capitals only, but nobody looks for them like that
	for(const QString &one : {text, text.toUpper()}) {
		const FilmTitle title = of("film " + one + ".mkv");
		if((title.key == "film") && (title.lines == 0) && title.codec.isEmpty() && title.audio.isEmpty() && (title.year == 0) && (title.marks != 0)) return title.is(Other) ? 0 : title.marks;
	}
	return 0;
}

bool FilmTitle::isNumber() const
{
	return !key.isEmpty() && (key.size() <= 3) && std::all_of(key.cbegin(), key.cend(), [](QChar c) { return c.isDigit(); });
}

static QStringList numbers(const QString &key)
{
	QStringList result;

	for(auto it = patterns().number.globalMatch(key); it.hasNext();) result << it.next().captured();		// "1 2" is not "2 1"
	return result;
}

double FilmTitle::similarity(const QString &key, const QString &other)
{
	if(key == other) return 1.0;
	if(key.isEmpty() || other.isEmpty() || (numbers(key) != numbers(other))) return 0.0;

	// what both have in common, in the same order
	QList<int> before(other.size() + 1, 0), line(other.size() + 1, 0);
	for(const QChar c : key) {
		for(qsizetype k = 0; k < other.size(); k++) line[k + 1] = (c == other.at(k)) ? before.at(k) + 1 : qMax(before.at(k + 1), line.at(k));
		std::swap(before, line);
	}
	return 2.0 * before.constLast() / static_cast<double>(key.size() + other.size());
}
