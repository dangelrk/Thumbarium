// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "series.h"

#include <QRegularExpression>

#include <algorithm>
#include <array>

static const int Season = 1000;		// below: the season is unknown

FilmTitle Series::titleOf(const QString &folder)
{
	FilmTitle title = FilmTitle::of(folder + ".x");		// a folder has no suffix that could be taken away

	title.marks &= ~(FilmTitle::Versions | FilmTitle::ThreeD);
	return title;
}

static const auto Options = QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption;

int Series::seasonOf(const QString &folder)
{
	// "Babylon 5 Season 3" is the third one, so the number behind the word comes first
	static const std::array<QRegularExpression, 2> all = {QRegularExpression("(?<![\\p{L}\\p{N}])(?:(?:staffel|season)[ ._-]*|s)(\\d{1,2})(?![\\p{L}\\p{N}])", Options),
														  QRegularExpression("(?<![\\p{L}\\p{N}])(\\d{1,2})[ ._-]{0,2}(?:staffel|season)", Options)};

	for(const QRegularExpression &pattern : all) {
		const QRegularExpressionMatch match = pattern.match(folder);
		if(match.hasMatch()) return match.captured(1).toInt();
	}
	return -1;
}

QList<int> Series::episodesOf(const QString &fileName, int season)
{
	static const QRegularExpression full("(?<![\\p{L}\\p{N}])s(\\d{1,2})[ ._-]?(?:ep?|folge)[ ._-]?(\\d{1,3})(?!\\d)", Options);
	static const QRegularExpression crossed("(?<!\\d)(\\d{1,2})x(\\d{2,3})(?!\\d)", Options);
	static const QRegularExpression alone("(?<!\\p{L})(?:ep?|episode|folge)[ ._-]?(\\d{1,4})(?!\\d)", Options);
	static const QRegularExpression number("^(\\d{1,4})(?!\\d)");
	// "0101-02" and "1-01_02", if the folder says that this is the season: it could be counted through
	static const QRegularExpression both("^(?:(\\d{2})|(\\d{1,2})[-_.])(\\d{2})(?!\\d)");
	// What may follow directly: "E03", "-E03", " & S01E03", "-1x03". A number alone may be anything
	// ("-10bit", "_16 Uhr 50"), it has to be the next one.
	static const QRegularExpression more("\\G(?:([ ._]?[-+&_,]?[ ._]?)(?:s\\d{1,2}[ ._-]?)?ep?(\\d{1,3})|([-_])(\\d{1,2}x)?(\\d{2,3})(?!\\p{L}|[ ._-]?bit|\\.\\d))(?![\\dp])", Options);
	const int longest = 12;		// more is no range
	const auto code	  = [](int part, int episode) { return (part >= 0) ? (part + 1) * Season + episode : episode; };
	const auto from	  = [&](int part, int first, qsizetype end) {
		QList<int> result = {code(part, first)};
		int		   last	  = first;
		while(true) {
			const QRegularExpressionMatch match = more.match(fileName, end);
			if(!match.hasMatch()) break;
			const bool bare = match.captured(2).isEmpty();
			const int  next = bare ? match.captured(5).toInt() : match.captured(2).toInt();
			if((next <= last) || (next > last + ((bare && match.captured(4).isEmpty()) ? 1 : longest))) break;
			const bool range = (bare ? match.captured(3) : match.captured(1)).contains('-');
			for(int episode = range ? last + 1 : next; episode <= next; episode++) result << code(part, episode);
			last = next;
			end	 = match.capturedEnd();
		}
		return result;
	};

	QRegularExpressionMatch match = full.match(fileName);
	if(!match.hasMatch()) match = crossed.match(fileName);
	if(match.hasMatch()) return from(match.captured(1).toInt(), match.captured(2).toInt(), match.capturedEnd());
	match = both.match(fileName);
	if(match.hasMatch() && (season >= 0) && ((match.captured(1) + match.captured(2)).toInt() == season)) {
		QList<int> result = from(season, match.captured(3).toInt(), match.capturedEnd());
		// "01-02" in the first season may also be both of them. If not, there is a "01-01" as well.
		if(match.captured(1).isEmpty() && (match.captured(2).size() == 2) && (match.captured(3).toInt() == season + 1)) result.prepend(code(season, season));
		return result;
	}

	match = alone.match(fileName);
	if(match.hasMatch()) {
		if(season < 0) season = seasonOf(fileName);		// "Staffel 2 Folge 1"
	} else {
		match = number.match(fileName);
		if(!match.hasMatch()) return {};
		const QString digits = match.captured(1);
		if((digits.size() == 4) && (digits.startsWith("19") || digits.startsWith("20"))) return {};		// a year
		// "716" is the 16th of the 7th season, but "016" is one of many
		if((digits.size() >= 3) && !digits.startsWith('0') && (digits.right(2) != "00")) return from(digits.chopped(2).toInt(), digits.right(2).toInt(), match.capturedEnd());
	}
	const int episode = match.captured(1).toInt();
	if((episode <= 0) || (episode >= Season)) return {};
	return from(season, episode, match.capturedEnd());
}

QString Series::nameOf(int episode)
{
	const QString number = QString("E%1").arg(episode % Season, 2, 10, QChar('0'));

	return (episode < Season) ? number : QString("S%1").arg(episode / Season - 1, 2, 10, QChar('0')) + number;
}

// 0: nobody can tell, 1: counted through, 2: by seasons
static int counting(const Series::Show &show)
{
	if((show.files == 0) || (show.numbered * 5 < show.files * 4)) return 0;
	// "2 Broke Girls": the same number everywhere is none, and a season may not have been recognized
	if(show.episodes.size() * 10 < static_cast<qsizetype>(show.numbered) * 9) return 0;
	const auto whole = std::count_if(show.episodes.cbegin(), show.episodes.cend(), [](int episode) { return episode < Season; });
	return (whole == 0) ? 2 : (whole == show.episodes.size()) ? 1 : 0;
}

QList<QList<Series::Copy>> Series::find(const QList<Show> &shows, bool similar, const std::function<bool()> &stop)
{
	QList<Duplicates::Film> films;
	QList<QList<Copy>>		result;

	films.reserve(shows.size());
	for(const Show &show : shows) {
		Duplicates::Film film;
		film.name  = show.name;
		film.title = show.title;
		films << film;
	}
	const QList<Duplicates::Group> groups = Duplicates::find(films, similar, {}, stop);
	for(const Duplicates::Group &group : groups) {
		if(stop()) return {};
		QList<Copy> copies;
		for(const Duplicates::Copy &copy : group.copies) copies << Copy{copy.film, Duplicates::Likely, {}};

		// with the year of only one it may be made once more, and the other the old one
		const auto same	   = [&](const Copy &a, const Copy &b) { return (shows.at(a.show).title.key == shows.at(b.show).title.key) && (shows.at(a.show).title.year == shows.at(b.show).title.year); };
		const int  way	   = counting(shows.at(copies.constFirst().show));
		const bool compare = (way != 0) && std::all_of(copies.cbegin(), copies.cend(), [&](const Copy &copy) { return counting(shows.at(copy.show)) == way; });
		if(compare) {
			for(Copy &copy : copies) {
				QSet<int> others;
				for(const Copy &other : std::as_const(copies)) if(same(copy, other)) others += shows.at(other.show).episodes;
				others -= shows.at(copy.show).episodes;
				copy.missing = others.values();
				std::sort(copy.missing.begin(), copy.missing.end());
			}
		}

		// complete ones first, then the better picture
		const auto rank = [&](const Copy &copy) {
			const Show &show = shows.at(copy.show);
			return std::array<qint64, 6>{compare ? -copy.missing.size() : show.files, show.title.is(FilmTitle::Incomplete) ? 0 : 1, show.title.is(FilmTitle::Recorded | FilmTitle::Upscaled) ? 0 : 1,
										 Duplicates::resolution(show.width, show.height, show.title.lines), ((show.codec == "hevc") || (show.codec == "av1")) ? 1 : 0, show.size};
		};
		std::stable_sort(copies.begin(), copies.end(), [&](const Copy &a, const Copy &b) { return rank(a) > rank(b); });
		const Copy best = copies.constFirst();
		for(Copy &copy : copies) {
			if(copy.show == best.show) copy.level = Duplicates::Same;
			// other seasons are no copy
			else if(!same(copy, best) || (compare && !shows.at(copy.show).episodes.intersects(shows.at(best.show).episodes))) copy.level = Duplicates::Possible;
		}
		result << copies;
	}
	return result;
}
