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

QList<int> Series::episodesOf(const QString &fileName, const QString &season)
{
	static const auto options = QRegularExpression::CaseInsensitiveOption;
	// "S01E02", "S01E02E03", "S01E02-03"
	static const QRegularExpression full("(?<![A-Za-z0-9])s(\\d{1,2})[ ._-]?e(\\d{1,3})(?:-?e?(\\d{1,3})(?![\\dp]))?(?!\\d)", options);
	static const QRegularExpression crossed("(?<!\\d)(\\d{1,2})x(\\d{2,3})(?!\\d)", options);
	static const QRegularExpression alone("(?<![A-Za-z])(?:e|ep|episode|folge)[ ._-]?(\\d{1,4})(?!\\d)", options);
	static const QRegularExpression number("^(\\d{1,4})(?!\\d)");
	static const QRegularExpression folder("^(?:s|staffel|season)[ ._-]?(\\d{1,2})(?!\\d)", options);
	const auto						code = [](int part, int episode) { return (part + 1) * Season + episode; };

	QRegularExpressionMatch match = full.match(fileName);
	if(match.hasMatch()) {
		const int  part = match.captured(1).toInt(), first = match.captured(2).toInt();
		QList<int> result = {code(part, first)};
		if(match.captured(3).toInt() == first + 1) result << code(part, first + 1);
		return result;
	}
	match = crossed.match(fileName);
	if(match.hasMatch()) return {code(match.captured(1).toInt(), match.captured(2).toInt())};

	const QRegularExpressionMatch place = folder.match(season);
	const int					  part	= place.hasMatch() ? place.captured(1).toInt() : -1;
	// "0101-02" and "1-01_02", if the folder says that this is the season: it could be counted through
	static const QRegularExpression both("^(?:(\\d{2})|(\\d{1,2})[-_.])(\\d{2})(?:[-_](\\d{2}))?(?!\\d)");
	match = both.match(fileName);
	if(match.hasMatch() && (part >= 0) && ((match.captured(1) + match.captured(2)).toInt() == part)) {
		const int first = match.captured(3).toInt();
		QList<int> result = {code(part, first)};
		if(match.captured(4).toInt() == first + 1) result << code(part, first + 1);
		return result;
	}
	match = alone.match(fileName);
	if(!match.hasMatch()) {
		match = number.match(fileName);
		if(!match.hasMatch()) return {};
		const QString digits = match.captured(1);
		// "716" is the 16th of the 7th season, but "016" is one of many
		if((digits.size() >= 3) && !digits.startsWith('0') && (digits.right(2) != "00")) return {code(digits.chopped(2).toInt(), digits.right(2).toInt())};
	}
	const int episode = match.captured(1).toInt();
	if((episode <= 0) || (episode >= Season)) return {};
	return {(part >= 0) ? code(part, episode) : episode};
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
