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

struct Patterns {
	const QRegularExpression size		= word("\\d{3,4}x(2160|1080|720|576|480|360)");
	const QRegularExpression lines		= word("(2160|1080|720|576|480|360)[pi]");
	const QRegularExpression bareLines	= word("(?<=\\s)(1080|720)(?=\\s+[xh]26[45]|\\s*$)");		// "720 x265"
	const QRegularExpression ultra		= word("4k|uhd");
	const QRegularExpression audio		= word("e?ac3d?|dts(?:[ ._-]?hd)?|truehd|aac|mp3|ddp?5[ ._]?1|dd\\+?|ddp?2[ ._]?0");
	const QRegularExpression codec		= word("[xh][ ._]?26[45]|x256|hevc|avc|xvid|divx|av1");
	const QRegularExpression edition	= word("director'?s[ ._-]?cut|extended(?:[ ._-]?(?:cut|edition|version))?|uncut|unrated|uncensored|remastered|restored|special[ ._-]edition|final[ ._-]cut|kinofassung|imax");
	// so short only behind a title: "DC League of ..." is none
	const QRegularExpression shortEdition = word("(?<=[\\p{L}\\p{N})\\]] )(?:dc|rm)");
	const QRegularExpression cut		= word("CUT", QRegularExpression::UseUnicodePropertiesOption);
	const QRegularExpression lineDubbed	= word("ld|line[ ._-]?dubbed|mic[ ._-]?dubbed");
	const QRegularExpression recorded	= word("hdtv|(?:tv|dvd|bd|br|web|vhs|sat|hd|dtv|pdtv|ts|cam)?[ ._-]?rip");
	const QRegularExpression threeD		= word("3dh?sbs|3dhou|3dou|3d");
	const QRegularExpression incomplete = QRegularExpression("\\(?\\s*incomplete\\s*\\)?", Words);
	const QRegularExpression disc		= word("(?:cd|disc|disk)[ ._-]?(\\d{1,2})");
	const QRegularExpression noise		= word("dvd|pal|ntsc|blu[ ._-]?ray|bdremux|remux|web[ ._-]?dl|amazonhd|amzn|nf|dtv|vhs|german|ger|deutsch|dl|dubbed|omu|eng|engl|english|subbed|complete|komplett"
											   "|usbd|bootleg|hk|ov|ai|fs|ws|regraded|upscaled?|hdr|sdr|10bit|8bit|5[ ._]1|2[ ._]0|open[ ._-]matte");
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
	if((lower == "truehd") || (lower == "aac") || (lower == "mp3")) return lower;
	return "ac3";
}

static QString videoCodec(const QString &name)
{
	const QString lower = name.toLower();

	if(lower.endsWith("265") || (lower == "hevc") || (lower == "x256")) return "hevc";		// a common typing error
	if(lower.endsWith("264") || (lower == "avc")) return "h264";
	return (lower == "av1") ? lower : QString("mpeg4");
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
		static const QStringList order = {"", "mp3", "aac", "ac3", "dts", "truehd"};
		const QString			 name  = audioCodec(it.next().captured());
		if(order.indexOf(name) > order.indexOf(result.audio)) result.audio = name;
	}
	for(auto it = p.codec.globalMatch(text); it.hasNext();) {
		const QString name = videoCodec(it.next().captured());
		if(result.codec.isEmpty() || (name == "hevc")) result.codec = name;
	}

	bool about = false;		// it says something about the copy
	const bool sized = text.contains(p.size) || text.contains(p.lines) || text.contains(p.codec);
	if(scene && sized) about = take(text, p.group);
	remember(p.size);
	remember(p.lines);
	remember(p.bareLines);
	if(take(text, p.ultra) && (result.lines == 0)) result.lines = 2160;
	take(text, p.technical);
	result.incomplete = take(text, p.incomplete);
	about			  = take(text, p.audio) || about;
	take(text, p.codec);
	result.threeD	  = take(text, p.threeD);
	result.edition	  = take(text, p.edition);
	text			  = text.simplified();
	result.edition	  = take(text, p.shortEdition) || result.edition;
	result.cut		  = take(text, p.cut) && !result.edition;
	result.lineDubbed = take(text, p.lineDubbed);
	result.recorded	  = take(text, p.recorded);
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

bool FilmTitle::isNumber() const
{
	return !key.isEmpty() && (title.size() <= 3) && std::all_of(title.cbegin(), title.cend(), [](QChar c) { return c.isDigit(); });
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
