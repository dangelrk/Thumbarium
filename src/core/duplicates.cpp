// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "duplicates.h"

#include <QHash>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <array>
#include <numeric>

static const double Similar = 0.9;
static const int	Better	= FilmTitle::Extended | FilmTitle::DirectorsCut | FilmTitle::FinalCut | FilmTitle::Uncut | FilmTitle::Unrated | FilmTitle::Uncensored | FilmTitle::Special;

namespace {

typedef std::array<qint64, 17> Rank;
const int VersionPlace = 7;		// in it

// Who belongs together, so far
class Sets
{
	public:
		Sets(qsizetype count, const Duplicates::Pairs &apart) : mParents(count)
		{
			std::iota(mParents.begin(), mParents.end(), 0);
			for(const auto &pair : apart) {
				mOpposed[pair.first] << pair.second;
				mOpposed[pair.second] << pair.first;
			}
		}

		qsizetype find(qsizetype i)
		{
			while(mParents.at(i) != i) i = mParents[i] = mParents.at(mParents.at(i));
			return i;
		}
		bool isApart(qsizetype i) const { return mOpposed.contains(i); }
		// False: somebody says that they are different, and a third one must not bring them together
		bool join(qsizetype a, qsizetype b)
		{
			a = find(a);
			b = find(b);
			if(a == b) return true;
			if(mOpposed.value(a).contains(b)) return false;
			if(a > b) std::swap(a, b);
			mParents[b] = a;
			const QSet<qsizetype> others = mOpposed.take(b);
			for(qsizetype other : others) {
				mOpposed[other].remove(b);
				mOpposed[other] << a;
				mOpposed[a] << other;
			}
			return true;
		}

	private:
		QList<qsizetype>					mParents;
		QHash<qsizetype, QSet<qsizetype>> mOpposed;		// of the first one in each set
};

} // namespace

// Films are often cut at the top and bottom, so one side is enough
int Duplicates::resolution(int width, int height, int lines)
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

	const int version = title.is(Better) ? 2 : title.is(FilmTitle::Cut) ? 0 : 1;

	return {film.failed ? 0 : 1,
			title.is(FilmTitle::Incomplete) ? 0 : 1,
			(folders.contains("preview") || folders.contains("previews")) ? 0 : 1,
			(title.part != 0) ? 0 : 1,
			title.is(FilmTitle::LineDubbed) ? 0 : 1,
			title.is(FilmTitle::Recorded) ? 0 : 1,
			title.is(FilmTitle::Upscaled) ? 0 : 1,
			version,
			Duplicates::resolution(film.width, film.height, title.lines),
			version,		// if all are equally long
			title.is(FilmTitle::Remastered | FilmTitle::Imax) ? 1 : 0,
			codec.isEmpty() ? 2 : codecs.value(codec, 1),		// who says nothing mostly has H.264
			sounds.value(audio, 0),
			containers.value(film.name.section('.', -1).toLower(), 0),
			static_cast<qint64>(film.width) * film.height,
			film.duration / 1000,
			film.size};
}

static bool isSameLength(qint64 a, qint64 b, bool exactly)
{
	const double ratio = static_cast<double>(qMax(a, b)) / static_cast<double>(qMin(a, b)), pal = 25.0 / 24.0;

	// on television a film runs a little faster
	const double most = exactly ? 1.005 : 1.02;
	if(exactly) return ratio <= most;		// four minutes more may be another version
	return (ratio <= most) || ((ratio >= pal / most) && (ratio <= pal * most));
}

static bool isSameFile(const Duplicates::Film &a, const Duplicates::Film &b)
{
	return !a.fingerprint.isEmpty() && (a.fingerprint == b.fingerprint) && (a.size == b.size);
}

Duplicates::Level Duplicates::compare(const Film &a, const Film &b)
{
	const FilmTitle &x = a.title, &y = b.title;

	if(isSameFile(a, b)) return Duplicates::Same;
	if((x.is(FilmTitle::ThreeD) != y.is(FilmTitle::ThreeD)) || ((x.part != 0) && (y.part != 0) && (x.part != y.part))) return Duplicates::Different;

	// one of them says to be another version: that may be a matter of a minute
	const bool version = (x.marks & FilmTitle::Versions) != (y.marks & FilmTitle::Versions);
	const bool known = (a.duration > 0) && (b.duration > 0), length = known && isSameLength(a.duration, b.duration, version);
	// made once more, unless it is as long
	if((x.year != 0) && (y.year != 0) && (x.year != y.year)) return length ? Duplicates::Possible : Duplicates::Different;
	if((known ? !length : version) || (x.key != y.key) || (x.part != y.part)) return Duplicates::Possible;
	return (known && (x.year == y.year)) ? Duplicates::Certain : Duplicates::Likely;
}

// Pairs of titles that look alike, the best first. Only those with a word in common are compared.
static QList<std::pair<QString, QString>> similarPairs(const QStringList &keys, const std::function<bool()> &stop)
{
	static const QSet<QString> small = {"der", "die", "das", "the", "a", "an", "ein", "eine", "le", "la", "les", "el", "und", "of", "von"};
	QHash<QString, QStringList> blocks;

	for(const QString &key : keys) {
		QStringList words = key.split(' ');
		words.removeIf([](const QString &word) { return small.contains(word); });
		if(words.isEmpty()) words = key.split(' ');
		const QString longest = *std::max_element(words.cbegin(), words.cend(), [](const QString &a, const QString &b) { return a.size() < b.size(); });
		// with other numbers it is another film, however alike
		const QString numbers = "\n" + FilmTitle::numbers(key);
		blocks[words.constFirst() + numbers] << key;
		if(longest != words.constFirst()) blocks[longest + numbers] << key;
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

QSet<QString> Duplicates::alike(const QStringList &keys, const std::function<bool()> &stop)
{
	QSet<QString> result;

	const QList<std::pair<QString, QString>> pairs = similarPairs(keys, stop);
	for(const auto &pair : pairs) result << pair.first << pair.second;
	return result;
}

QList<Duplicates::Group> Duplicates::find(const QList<Film> &films, bool similar, const Pairs &apart, const std::function<bool()> &stop)
{
	QList<Rank>									   ranks;
	QMap<QString, QList<qsizetype>>				   titles;		// in a fixed order
	QHash<std::pair<QByteArray, qint64>, QList<qsizetype>> files;		// several if some of them are different all the same
	Sets										   sets(films.size(), apart);

	ranks.reserve(films.size());
	for(qsizetype i = 0; i < films.size(); i++) {
		if(((i & 63) == 0) && stop()) return {};
		const Film &film = films.at(i);
		ranks << rankOf(film, film.title);
		if(!film.title.key.isEmpty() && !film.episode) titles[film.title.key] << i;
		if(film.fingerprint.isEmpty()) continue;
		QList<qsizetype> &known = files[{film.fingerprint, film.size}];
		if(std::none_of(known.cbegin(), known.cend(), [&](qsizetype other) { return sets.join(other, i); })) known << i;
	}

	const auto level = [&](qsizetype a, qsizetype b) { return compare(films.at(a), films.at(b)); };
	for(const QList<qsizetype> &same : std::as_const(titles)) {
		if(stop()) return {};
		// If somebody has taken some of them apart, those that fit best come together first
		const bool		   some	  = !apart.isEmpty() && std::any_of(same.cbegin(), same.cend(), [&sets](qsizetype i) { return sets.isApart(i); });
		const QList<Level> lowest = some ? QList<Level>{Certain, Likely, Possible} : QList<Level>{Possible};
		for(Level least : lowest) {
			for(qsizetype i = 0; i < same.size(); i++) {
				if(stop()) return {};
				for(qsizetype k = i + 1; k < same.size(); k++) if((sets.find(same.at(i)) != sets.find(same.at(k))) && (level(same.at(i), same.at(k)) >= least)) sets.join(same.at(i), same.at(k));
			}
		}
	}

	if(similar) {
		// A like B and B like C does not make A like C: a title has to fit to all in its family
		QHash<QString, QStringList> families;
		QHash<QString, QString>		familyOf;
		for(auto it = titles.keyBegin(); it != titles.keyEnd(); ++it) {
			families.insert(*it, {*it});
			familyOf.insert(*it, *it);
		}
		const QList<std::pair<QString, QString>> pairs = similarPairs(titles.keys(), stop);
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
		// of the same length it is the same version, whatever the name says: the picture counts
		const auto [shortest, longest] = std::minmax_element(list.cbegin(), list.cend(), [&films](qsizetype a, qsizetype b) { return films.at(a).duration < films.at(b).duration; });
		if((films.at(*shortest).duration > 0) && isSameLength(films.at(*shortest).duration, films.at(*longest).duration, true)) for(qsizetype i : std::as_const(list)) ranks[i][VersionPlace] = 0;
		std::sort(list.begin(), list.end(), [&](qsizetype a, qsizetype b) { return (ranks.at(a) != ranks.at(b)) ? (ranks.at(a) > ranks.at(b)) : (a < b); });
		Group group;
		const FilmTitle &best = films.at(list.constFirst()).title;
		const QString	 name = best.title.isEmpty() ? best.key : best.title;
		group.title = (best.year != 0) ? QString("%1 (%2)").arg(name).arg(best.year) : name;
		for(qsizetype i : std::as_const(list)) {
			// only a third one may connect it with the best
			const Level found = (i == list.constFirst()) ? Same : qMax(Possible, level(list.constFirst(), i));
			// not read so far, with a better picture than the "best" one or the only one in the
			// chosen language: only people can decide
			const Film &one = films.at(i), &first = films.at(list.constFirst());
			const bool	unsure = (found != Same) && ((one.duration <= 0) || (first.duration <= 0) || (one.width <= 0) || (first.width <= 0) || (Duplicates::resolution(one.width, one.height, 0) > Duplicates::resolution(first.width, first.height, 0)) || (first.foreign && !one.foreign));
			group.copies << Copy{i, found, unsure};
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
