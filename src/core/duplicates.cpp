// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "duplicates.h"

#include "filmtitle.h"

#include <QHash>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <array>
#include <numeric>

static const double Similar = 0.9;

namespace {

typedef std::array<qint64, 13> Rank;

struct Entry {
	FilmTitle title;
	Rank	  rank;
};

// Who belongs together, so far
class Sets
{
	public:
		explicit Sets(qsizetype count) : mParents(count) { std::iota(mParents.begin(), mParents.end(), 0); }

		qsizetype find(qsizetype i)
		{
			while(mParents.at(i) != i) i = mParents[i] = mParents.at(mParents.at(i));
			return i;
		}
		void join(qsizetype a, qsizetype b)
		{
			a = find(a);
			b = find(b);
			mParents[qMax(a, b)] = qMin(a, b);
		}

	private:
		QList<qsizetype> mParents;
};

} // namespace

// Films are often cut at the top and bottom, so one side is enough
static int resolution(int width, int height, int lines)
{
	const int longer = qMax(width, height), shorter = qMin(width, height);

	if(shorter <= 0) return (lines >= 2160) ? 5 : (lines >= 1080) ? 3 : (lines >= 720) ? 2 : (lines > 0) ? 1 : 0;
	if((longer >= 7000) || (shorter >= 4000)) return 6;
	if((longer >= 3200) || (shorter >= 2000)) return 5;
	if((longer >= 2300) || (shorter >= 1300)) return 4;
	if((longer >= 1700) || (shorter >= 1000)) return 3;
	return ((longer >= 1200) || (shorter >= 700)) ? 2 : 1;
}

// The larger the better, the first difference decides
static Rank rankOf(const Duplicates::Film &film, const FilmTitle &title)
{
	static const QHash<QString, int> codecs = {{"hevc", 3}, {"av1", 3}, {"vvc", 3}, {"h264", 2}, {"vp9", 2}}, sounds = {{"mp3", 1}, {"aac", 2}, {"opus", 2}, {"ac3", 3}, {"eac3", 3}, {"dts", 3}, {"truehd", 3}, {"flac", 3}};
	static const QHash<QString, int> containers = {{"mkv", 2}, {"mp4", 1}, {"m4v", 1}};
	const QStringList folders = film.folder.toLower().split('/');
	const QString	  codec = film.codec.isEmpty() ? title.codec : film.codec, audio = film.audio.isEmpty() ? title.audio : film.audio;

	return {film.failed ? 0 : 1,
			title.incomplete ? 0 : 1,
			(folders.contains("preview") || folders.contains("previews")) ? 0 : 1,
			title.lineDubbed ? 0 : 1,
			title.recorded ? 0 : 1,
			title.edition ? 2 : title.cut ? 0 : 1,
			resolution(film.width, film.height, title.lines),
			codec.isEmpty() ? 2 : codecs.value(codec, 1),		// who says nothing mostly has H.264
			sounds.value(audio, 0),
			containers.value(film.name.section('.', -1).toLower(), 0),
			static_cast<qint64>(film.width) * film.height,
			film.duration / 1000,
			film.size};
}

static bool isSameLength(qint64 a, qint64 b)
{
	const double ratio = static_cast<double>(qMax(a, b)) / static_cast<double>(qMin(a, b)), pal = 25.0 / 24.0;

	// on television a film runs a little faster
	return (ratio <= 1.02) || ((ratio >= pal / 1.02) && (ratio <= pal * 1.02));
}

static bool isSameFile(const Duplicates::Film &a, const Duplicates::Film &b)
{
	return !a.fingerprint.isEmpty() && (a.fingerprint == b.fingerprint) && (a.size == b.size);
}

// Both have the same title, or a similar one
static Duplicates::Level compare(const Duplicates::Film &a, const FilmTitle &x, const Duplicates::Film &b, const FilmTitle &y)
{
	if(isSameFile(a, b)) return Duplicates::Same;
	if((x.threeD != y.threeD) || ((x.part != 0) && (y.part != 0) && (x.part != y.part))) return Duplicates::Different;

	const bool known = (a.duration > 0) && (b.duration > 0), length = known && isSameLength(a.duration, b.duration);
	// made once more, unless it is as long
	if((x.year != 0) && (y.year != 0) && (x.year != y.year)) return length ? Duplicates::Possible : Duplicates::Different;
	if((known && !length) || (x.key != y.key)) return Duplicates::Possible;
	return (known && (x.year == y.year)) ? Duplicates::Certain : Duplicates::Likely;
}

// Pairs of titles that look alike, the best first. Only those with a word in common are compared.
static QList<std::pair<QString, QString>> alike(const QStringList &keys, const std::function<bool()> &stop)
{
	static const QSet<QString> small = {"der", "die", "das", "the", "a", "an", "ein", "eine", "le", "la", "les", "el", "und", "of", "von"};
	QHash<QString, QStringList> blocks;

	for(const QString &key : keys) {
		QStringList words = key.split(' ');
		words.removeIf([](const QString &word) { return small.contains(word); });
		if(words.isEmpty()) words = key.split(' ');
		const QString longest = *std::max_element(words.cbegin(), words.cend(), [](const QString &a, const QString &b) { return a.size() < b.size(); });
		blocks[words.constFirst()] << key;
		if(longest != words.constFirst()) blocks[longest] << key;
	}

	QMap<std::pair<QString, QString>, double> found;
	for(const QStringList &block : std::as_const(blocks)) {
		for(qsizetype i = 0; i < block.size(); i++) {
			if(stop()) return {};
			for(qsizetype k = i + 1; k < block.size(); k++) {
				const QString &a = block.at(i), &b = block.at(k);
				if(2.0 * qMin(a.size(), b.size()) < Similar * (a.size() + b.size())) continue;
				const double value = FilmTitle::similarity(a, b);
				if(value >= Similar) found.insert(std::minmax(a, b), value);
			}
		}
	}
	QList<std::pair<QString, QString>> result = found.keys();
	std::stable_sort(result.begin(), result.end(), [&found](const auto &a, const auto &b) { return found.value(a) > found.value(b); });
	return result;
}

QList<Duplicates::Group> Duplicates::find(const QList<Film> &films, bool similar, const std::function<bool()> &stop)
{
	QList<Entry>								   entries;
	QMap<QString, QList<qsizetype>>				   titles;		// in a fixed order
	QHash<std::pair<QByteArray, qint64>, qsizetype> files;
	Sets										   sets(films.size());

	entries.reserve(films.size());
	QHash<QString, int> numbered;		// films with a number for a name, less the others in their folder
	for(qsizetype i = 0; i < films.size(); i++) {
		if(((i & 63) == 0) && stop()) return {};
		const FilmTitle title = FilmTitle::of(films.at(i).name);
		entries << Entry{title, rankOf(films.at(i), title)};
		numbered[films.at(i).folder] += title.isNumber() ? 1 : -1;
	}
	for(qsizetype i = 0; i < films.size(); i++) {
		const Film		&film  = films.at(i);
		const FilmTitle &title = entries.at(i).title;
		// episodes of whatever the folder is called
		const bool episode = title.isNumber() && (numbered.value(film.folder) > 1);
		if(!title.key.isEmpty() && !episode) titles[title.key] << i;
		if(film.fingerprint.isEmpty()) continue;
		const auto known = files.constFind({film.fingerprint, film.size});
		if(known != files.constEnd()) sets.join(*known, i);
		else						  files.insert({film.fingerprint, film.size}, i);
	}

	const auto level = [&](qsizetype a, qsizetype b) { return compare(films.at(a), entries.at(a).title, films.at(b), entries.at(b).title); };
	for(const QList<qsizetype> &same : std::as_const(titles)) {
		if(stop()) return {};
		for(qsizetype i = 0; i < same.size(); i++) for(qsizetype k = i + 1; k < same.size(); k++) if((sets.find(same.at(i)) != sets.find(same.at(k))) && (level(same.at(i), same.at(k)) != Different)) sets.join(same.at(i), same.at(k));
	}

	if(similar) {
		// A like B and B like C does not make A like C: a title has to fit to all in its family
		QHash<QString, QStringList> families;
		QHash<QString, QString>		familyOf;
		for(auto it = titles.keyBegin(); it != titles.keyEnd(); ++it) {
			families.insert(*it, {*it});
			familyOf.insert(*it, *it);
		}
		const QList<std::pair<QString, QString>> pairs = alike(titles.keys(), stop);
		for(const auto &pair : pairs) {
			if(stop()) return {};
			const QString a = familyOf.value(pair.first), b = familyOf.value(pair.second);
			if(a == b) continue;
			const QStringList first = families.value(a), second = families.value(b);
			if(!std::all_of(first.cbegin(), first.cend(), [&second](const QString &x) { return std::all_of(second.cbegin(), second.cend(), [&x](const QString &y) { return FilmTitle::similarity(x, y) >= Similar; }); })) continue;
			families[a] += second;
			families.remove(b);
			for(const QString &key : second) familyOf[key] = a;
			for(const QString &x : first) for(const QString &y : second) for(qsizetype i : titles.value(x)) for(qsizetype k : titles.value(y)) if(level(i, k) != Different) sets.join(i, k);
		}
	}

	QMap<qsizetype, QList<qsizetype>> members;
	for(qsizetype i = 0; i < films.size(); i++) members[sets.find(i)] << i;
	QList<Group> result;
	for(QList<qsizetype> &list : members) {
		if(list.size() < 2) continue;
		std::sort(list.begin(), list.end(), [&](qsizetype a, qsizetype b) { return (entries.at(a).rank != entries.at(b).rank) ? (entries.at(a).rank > entries.at(b).rank) : (a < b); });
		Group group;
		const FilmTitle &best = entries.at(list.constFirst()).title;
		group.title = (best.year != 0) ? QString("%1 (%2)").arg(best.title).arg(best.year) : best.title;
		for(qsizetype i : std::as_const(list)) {
			// only a third one may connect it with the best
			const Level found = (i == list.constFirst()) ? Same : qMax(Possible, level(list.constFirst(), i));
			group.copies << Copy{i, found};
			group.level = qMin(group.level, found);
		}
		result << group;
	}
	return result;
}

QStringList Duplicates::usualExceptions()
{
	return {"Series", "Series to check", "Series to watch", "Serien"};
}

bool Duplicates::isExcepted(const QString &folder, const QStringList &names)
{
	const QStringList parts = folder.split('/', Qt::SkipEmptyParts);

	return std::any_of(parts.cbegin(), parts.cend(), [&names](const QString &part) { return names.contains(part, Qt::CaseInsensitive); });
}
