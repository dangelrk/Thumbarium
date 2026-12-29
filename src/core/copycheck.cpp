// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "copycheck.h"

#include "catalogsettings.h"
#include "drive.h"
#include "duplicates.h"
#include "entryrecord.h"
#include "filetype.h"
#include "filmrecord.h"
#include "mediumrecord.h"
#include "originalfile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QSqlQuery>
#include <QVariant>
#include <QtEndian>

#include <algorithm>
#include <optional>

namespace {

struct Copy {
	bool			 known = false;		// still in the catalog as it was
	Duplicates::Film film;
	DataBase::Id	 medium = 0;
	QString			 path;				// empty: not there now
	bool			 indirect = false;	// by way of a network, or a letter for a folder
};

class Checker
{
	public:
		explicit Checker(DataBase *db) : mDB(db) {}

		bool load(const EntryRef &ref, Copy &copy);
		bool isSameFile(const Copy &a, const Copy &b);
		static bool isSameContent(const Copy &a, const Copy &b);
		static bool isReadable(const Copy &copy);

	private:
		struct Place {
			DataBase::Id medium = 0;
			QString		 path;		// below the medium
		};
		DataBase						 *mDB;
		QHash<DataBase::Id, Place>		  mFolders;
		QHash<DataBase::Id, QString>	  mRoots;
		QHash<std::pair<QString, QString>, bool> mTwins;		// two ways to the same folder

		bool placeOf(DataBase::Id folder, Place &place);
};

} // namespace

bool Checker::placeOf(DataBase::Id folder, Place &place)
{
	const auto known = mFolders.constFind(folder);
	if(known != mFolders.cend()) {
		place = *known;
		return true;
	}

	QSqlQuery	 query = mDB->newQuery();
	QStringList	 path;
	DataBase::Id id = folder;
	if(!query.prepare("SELECT parent, name FROM Folder WHERE id = ?")) return false;
	while(true) {
		query.bindValue(0, id);
		if(!query.exec() || !query.next() || (path.size() > 1000)) return false;
		if(query.value(0).isNull()) break;
		path.prepend(query.value(1).toString());
		id = query.value(0).toLongLong();
	}
	place = {id, path.join('/')};
	mFolders.insert(folder, place);
	return true;
}

bool Checker::load(const EntryRef &ref, Copy &copy)
{
	QSqlQuery query = mDB->newQuery();

	query.prepare(QString("SELECT e.filesize, e.fingerprint, e.status, d.duration, d.width, d.height, ") + FilmRecord::Columns
				  + " FROM Entry e LEFT JOIN Detail d ON d.entry = e.id LEFT JOIN Film f ON f.entry = e.id WHERE e.id = ? AND e.folder = ? AND e.filename = ?");
	query.addBindValue(ref.id);
	query.addBindValue(ref.folder);
	query.addBindValue(ref.name);
	if(!query.exec()) return false;
	copy.film.name = ref.name;
	if(!query.next()) return true;		// deleted meanwhile, the list may be older
	copy.known			  = true;
	copy.film.size		  = query.value(0).toLongLong();
	copy.film.fingerprint = query.value(1).toByteArray();
	copy.film.failed	  = (query.value(2).toInt() == EntryRecord::ES_FAILED);
	copy.film.duration	  = query.value(3).toLongLong();
	copy.film.width		  = query.value(4).toInt();
	copy.film.height	  = query.value(5).toInt();
	copy.film.title		  = FilmRecord::read(query, 6, ref.name, mDB->getSettings()->naming());
	query.finish();

	Place place;
	if(!placeOf(ref.folder, place)) return false;
	copy.medium = place.medium;
	if(!mRoots.contains(place.medium)) {
		MediumRecord medium;
		QString		 root;
		if(medium.load(mDB, place.medium)) {
			const QList<MediumRecord::Place> places = medium.locate(true);
			if(!places.isEmpty()) root = places.constFirst().path;
		}
		mRoots.insert(place.medium, root);
	}
	const QString root = mRoots.value(place.medium);
	if(root.isEmpty()) return true;
	const QFileInfo file(QDir(root).filePath(place.path.isEmpty() ? ref.name : place.path + '/' + ref.name));
	if(!file.isFile() || (file.size() != copy.film.size)) return true;
	copy.path	  = file.absoluteFilePath();
	copy.indirect = !MediumRecord::isReal(root) || Drive::isNetwork(root);
	return true;
}

bool Checker::isSameFile(const Copy &a, const Copy &b)
{
	if(a.path.isEmpty() || b.path.isEmpty() || (a.film.size != b.film.size)) return false;

	if(OriginalFile::isSameFile(a.path, b.path)) return true;
	// A share may show the same disk once more, then the system does not know
	if((!a.indirect && !b.indirect) || (a.medium == b.medium) || (a.film.name.compare(b.film.name, Qt::CaseInsensitive) != 0)) return false;
	// other folders of the same two media may well be different
	const std::pair<QString, QString> folders(QFileInfo(a.path).path(), QFileInfo(b.path).path());
	auto twin = mTwins.constFind(folders);
	// if nobody can tell, rather one warning too many
	if(twin == mTwins.cend()) twin = mTwins.insert(folders, MediumRecord::isSameFolder(folders.first, folders.second).value_or(true));
	return *twin;
}

// The beginning is the same, that is known. A copy that was interrupted is empty further on.
bool Checker::isSameContent(const Copy &a, const Copy &b)
{
	const int	 parts = 12;
	const qint64 length = 65536;
	QFile		 one(a.path), other(b.path);

	if(a.path.isEmpty()) return false;		// it may be connected before somebody answers
	if(!one.open(QIODevice::ReadOnly) || !other.open(QIODevice::ReadOnly)) return false;
	if(one.size() <= parts * length) {		// a photo: nothing is left out
		while(!one.atEnd()) {
			const QByteArray data = one.read(length);
			if(data.isEmpty() || (data != other.read(length))) return false;
		}
		return true;
	}
	const qint64 last = one.size() - length;
	for(int i = 1; i <= parts; i++) {
		const qint64 place = last / parts * i + ((i == parts) ? last % parts : 0);
		if(!one.seek(place) || !other.seek(place)) return false;
		const QByteArray data = one.read(length);
		if((data.isEmpty() && (one.size() > 0)) || (data != other.read(length))) return false;
	}
	return true;
}

// Whether the end is there that the beginning tells of. For what has no such number: true.
// "padded": nothing but zeros at the end is all right.
static bool isWhole(QFile &file, bool &padded)
{
	const QByteArray head = file.seek(0) ? file.read(64) : QByteArray();
	const qint64	 size = file.size();

	if(head.size() < 64) return !head.isEmpty();
	if(head.startsWith("RIFF")) {
		// a large AVI has one piece of about 1 GB behind the other
		QByteArray piece = head.left(8);
		qint64	   at	 = 0;
		for(int i = 0; (i < 10000) && piece.startsWith("RIFF") && (piece.size() == 8); i++) {
			const qint64 length = qFromLittleEndian<quint32>(piece.constData() + 4);
			if((length == 0) || (length == 0xffffffffLL)) return true;
			if(length > size - at) return false;		// some count the first 8 bytes as well
			at += 8 + length + (length & 1);
			piece = file.seek(at) ? file.read(8) : QByteArray();
		}
		return true;
	}
	if(head.startsWith("\x1a\x45\xdf\xa3")) {		// Matroska: a head, then everything else in one piece
		qsizetype  at	  = 4;
		const auto number = [&head, &at](bool &known) {
			const int first = (at < head.size()) ? static_cast<uchar>(head.at(at)) : 0;
			int		  bytes = 1;
			while((bytes <= 8) && !(first & (0x100 >> bytes))) bytes++;
			if((bytes > 8) || (at + bytes > head.size())) return qint64(-1);
			qint64 value = first & ((0x100 >> bytes) - 1);
			for(int i = 1; i < bytes; i++) value = (value << 8) | static_cast<uchar>(head.at(at + i));
			at += bytes;
			known = value != (qint64(1) << (7 * bytes)) - 1;
			return value;
		};
		bool		 known = false;
		const qint64 skip  = number(known);
		if((skip < 0) || (skip > head.size() - at)) return true;
		at += skip;
		if(head.mid(at, 4) != "\x18\x53\x80\x67") return true;
		at += 4;
		const qint64 length = number(known);
		return (length < 0) || !known || (length <= size - at);
	}
	if(head.mid(4, 4) == "ftyp") {		// MP4: one piece behind the other
		static const QList<QByteArray> known = {"ftyp", "mdat", "moov", "moof", "mfra", "free", "skip", "wide", "uuid", "meta", "sidx", "styp", "udta"};
		bool   index = false;		// without it nothing can be played
		qint64 at	 = 0;
		for(int i = 0; (i < 1000) && (size - at >= 8); i++) {
			const QByteArray piece = file.seek(at) ? file.read(16) : QByteArray();
			if(piece.size() < 8) return false;
			const QByteArray type	= piece.mid(4, 4);
			quint64			 length = qFromBigEndian<quint32>(piece.constData());
			index = index || (type == "moov");
			padded = index && ((type == "free") || (type == "skip") || (piece.left(8).count('\0') == 8));
			if(!known.contains(type)) return index || (piece.left(8).count('\0') < 8);		// some cameras add something of their own
			if(length == 0) return true;		// up to the end
			if((length == 1) && (piece.size() == 16)) length = qFromBigEndian<quint64>(piece.constData() + 8);
			if(length < 8) return true;
			if(length > static_cast<quint64>(size - at)) return false;
			at += static_cast<qint64>(length);
		}
	}
	return true;
}

// The catalog may say so, but that was some time ago. A copy that was interrupted is
// shorter than it should be, or has its size and nothing in the end.
bool Checker::isReadable(const Copy &copy)
{
	QFile file(copy.path);

	if((file.size() == 0) || !file.open(QIODevice::ReadOnly) || file.read(4096).isEmpty()) return false;
	const qint64 length = 65536;
	if(!file.seek(qMax<qint64>(0, file.size() - length))) return false;
	const QByteArray end = file.read(length);
	if(end.isEmpty()) return false;
	if(FileType::fromFileName(copy.film.name) != FileType::GT_VIDEO) return true;		// a photo may be black there
	bool padded = false;
	return isWhole(file, padded) && (padded || (end.count('\0') < end.size()));
}

bool CopyCheck::run(DataBase *db, const QList<File> &files, Result &result, const std::function<bool()> &stop)
{
	QMap<int, QList<File>> groups;
	Checker				   checker(db);

	result = Result();
	for(const File &file : files) groups[file.group] << file;
	for(const QList<File> &group : std::as_const(groups)) {
		QList<Copy>		 copies(group.size());
		QList<qsizetype> removed;
		for(qsizetype i = 0; i < group.size(); i++) {
			if(stop() || !checker.load(group.at(i).ref, copies[i])) return false;
			if(group.at(i).remove) removed << i;
		}
		for(qsizetype i : std::as_const(removed)) {
			const Copy &gone = copies.at(i);
			bool		left = false, away = false;
			for(qsizetype k = 0; !left && (k < copies.size()); k++) {
				const Copy &other = copies.at(k);
				if(stop()) return false;
				if(group.at(k).remove || !other.known || other.film.failed || group.at(i).apart || group.at(k).apart) continue;
				Duplicates::Level level = Duplicates::compare(gone.film, other.film);
				if(level < Duplicates::Likely) continue;
				// Nobody has looked into one of them: the name alone is no proof, and it may be empty
				if((level != Duplicates::Same) && ((gone.film.duration <= 0) || (other.film.duration <= 0))) continue;
				if(other.film.title.is(FilmTitle::Incomplete) && !gone.film.title.is(FilmTitle::Incomplete)) continue;
				if(other.path.isEmpty()) {
					away = true;
					continue;
				}
				if(std::any_of(removed.cbegin(), removed.cend(), [&](qsizetype one) { return checker.isSameFile(copies.at(one), other); })) continue;
				left = Checker::isReadable(other) && ((level != Duplicates::Same) || Checker::isSameContent(gone, other));
			}
			if(!left) (away ? result.away : result.lost) << group.at(i).ref.name;
		}
	}
	return true;
}
