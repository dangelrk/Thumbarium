// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "albums.h"

#include <QHash>
#include <QMap>
#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <numeric>

static const auto Options = QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption;

bool Albums::isDisc(const QString &folder)
{
	static const QRegularExpression pattern("^(?:cd|disc|disk|scheibe|lp)[ ._-]?\\d{1,2}(?!\\d)", Options);

	return folder.contains(pattern);
}

bool Albums::isLossless(const QString &codec)
{
	static const QStringList names = {"flac", "alac", "ape", "wavpack", "tta", "tak", "mlp", "truehd", "shorten"};

	return names.contains(codec) || codec.startsWith("pcm_");
}

Albums::Album Albums::named(const QString &folder, const QString &album, const QString &artist)
{
	static const QRegularExpression technical("[\\[(][^\\[\\]()]*(?:flac|mp3|m4a|aac|ogg|alac|kbps|kbit|\\d{2} ?bit|khz|web|vinyl|lossless|320|v0)[^\\[\\]()]*[\\])]", Options);
	static const QRegularExpression year("[\\[(](?:19|20)\\d\\d[\\])]|^(?:19|20)\\d\\d\\s*[-.]\\s+|(?<=\\s-\\s)(?:19|20)\\d\\d\\s+-\\s+", Options);
	static const QRegularExpression disc("[\\s,(\\[-]*(?:cd|disc|disk)[ ._-]?\\d{1,2}[\\])]?\\s*$", Options);
	static const QRegularExpression separator("\\s+[-\\x{2013}]\\s+");
	Album  result;
	QString name = album.trimmed();

	result.artist = FilmTitle::plain(artist);
	if(name.isEmpty()) {
		name = folder;
		if(!name.contains(' ')) name.replace('_', ' ');
		name.remove(technical);
		name.remove(year);
		// "Artist - Album"
		const QRegularExpressionMatch match = separator.match(name.trimmed());
		if(match.hasMatch() && (match.capturedStart() > 0)) {
			name = name.trimmed();
			if(result.artist.isEmpty()) result.artist = FilmTitle::plain(name.left(match.capturedStart()));
			name = name.mid(match.capturedEnd());
		}
	}
	name.remove(technical);
	name.remove(year);
	const QString whole = name;
	name.remove(disc);
	result.key = FilmTitle::plain(name.trimmed().isEmpty() ? whole : name);
	static const QStringList several = {"various artists", "various", "va", "verschiedene", "verschiedene interpreten", "diverse"};
	if(several.contains(result.artist)) result.artist.clear();
	return result;
}

Albums::Track Albums::track(const QString &fileName, const QString &title, qint64 duration)
{
	static const QRegularExpression number("^\\s*(?:\\d{1,2}-)?\\d{1,3}[\\s._-]+(?=\\S)");
	Track result;

	result.duration = duration;
	result.name		= title.trimmed();
	if(result.name.isEmpty()) {		// "01 - Artist - Title.mp3"
		const qsizetype dot = fileName.lastIndexOf('.');
		result.name = (dot > 0) ? fileName.left(dot) : fileName;
		QString bare = result.name;
		bare.replace('_', ' ').remove(number);
		result.key = FilmTitle::plain(bare.section(" - ", -1));
		return result;
	}
	result.key = FilmTitle::plain(result.name);
	return result;
}

namespace {

// Which tracks of the other one are not in this one, and how many are in both
struct Comparison {
	QList<qsizetype> missing;
	int				 shared = 0;
};

} // namespace

static Comparison compare(const Albums::Album &album, const Albums::Album &other)
{
	QHash<QString, QList<qsizetype>> byTitle;
	QList<bool>						 used(album.tracks.size(), false);
	QList<qsizetype>				 left;
	Comparison						 result;

	for(qsizetype i = 0; i < album.tracks.size(); i++) if(!album.tracks.at(i).key.isEmpty()) byTitle[album.tracks.at(i).key] << i;
	for(qsizetype i = 0; i < other.tracks.size(); i++) {
		const auto found = byTitle.find(other.tracks.at(i).key);
		if((found == byTitle.end()) || found->isEmpty()) {
			left << i;
			continue;
		}
		used[found->takeFirst()] = true;
		result.shared++;
	}

	// One has no titles, or they are written in another way: a second more or less is an encoder
	QMultiMap<qint64, qsizetype> lengths;
	for(qsizetype i = 0; !left.isEmpty() && (i < album.tracks.size()); i++) if(!used.at(i) && (album.tracks.at(i).duration > 0)) lengths.insert(album.tracks.at(i).duration, i);
	for(qsizetype i : std::as_const(left)) {
		const qint64 duration = other.tracks.at(i).duration;
		const auto	 found	  = lengths.lowerBound(duration - 1000);
		if((duration > 0) && (found != lengths.end()) && (found.key() <= duration + 1000)) {
			lengths.erase(found);
			result.shared++;
		} else {
			result.missing << i;
		}
	}
	return result;
}

QList<QList<Albums::Copy>> Albums::find(const QList<Album> &albums, const std::function<bool()> &stop)
{
	QMap<QString, QList<qsizetype>> names;
	QList<QList<Copy>>				result;

	for(qsizetype i = 0; i < albums.size(); i++) if(!albums.at(i).key.isEmpty()) names[albums.at(i).key] << i;
	const auto artists = [&](qsizetype a, qsizetype b) { return albums.at(a).artist.isEmpty() || albums.at(b).artist.isEmpty() || (albums.at(a).artist == albums.at(b).artist); };
	const auto level   = [&](qsizetype a, qsizetype b) {
		const Album &x = albums.at(a), &y = albums.at(b);
		if(!artists(a, b)) return Duplicates::Different;
		if(x.tracks.isEmpty() || y.tracks.isEmpty()) return Duplicates::Possible;		// not read so far
		const qsizetype less   = qMin(x.tracks.size(), y.tracks.size());
		const int		shared = compare(x, y).shared;
		if(shared * 4 < less) return Duplicates::Different;		// only called the same
		return (shared * 4 >= less * 3) ? Duplicates::Likely : Duplicates::Possible;
	};

	for(const QList<qsizetype> &same : std::as_const(names)) {
		if(same.size() < 2) continue;
		// who belongs together: each to the first group it fits to
		QList<QList<qsizetype>> groups;
		for(qsizetype i : same) {
			if(stop()) return {};
			const auto group = std::find_if(groups.begin(), groups.end(), [&](const QList<qsizetype> &one) { return level(one.constFirst(), i) != Duplicates::Different; });
			if(group != groups.end()) *group << i;
			else					  groups << QList<qsizetype>{i};
		}
		for(const QList<qsizetype> &group : std::as_const(groups)) {
			if(group.size() < 2) continue;
			QList<Copy> copies;
			for(qsizetype i : group) {
				Copy		  copy{i, Duplicates::Same, {}};
				QSet<QString> seen;
				for(qsizetype k : group) {
					if((i == k) || albums.at(i).tracks.isEmpty()) continue;
					const Comparison both = compare(albums.at(i), albums.at(k));
					for(qsizetype track : both.missing) {
						const Track &one = albums.at(k).tracks.at(track);
						if(seen.contains(one.key)) continue;
						seen << one.key;
						copy.missing << one.name;
					}
				}
				copies << copy;
			}
			const auto rank = [&albums](const Copy &copy) {
				const Album &album = albums.at(copy.album);
				return std::array<qint64, 4>{-copy.missing.size(), album.lossless ? 1 : 0, album.bitRate, album.size};
			};
			std::stable_sort(copies.begin(), copies.end(), [&rank](const Copy &a, const Copy &b) { return rank(a) > rank(b); });
			for(Copy &copy : copies) if(copy.album != copies.constFirst().album) copy.level = qMax(Duplicates::Possible, level(copies.constFirst().album, copy.album));
			result << copies;
		}
	}
	return result;
}
