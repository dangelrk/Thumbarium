// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "copycheck.h"

#include "catalogsettings.h"
#include "drive.h"
#include "duplicates.h"
#include "entryrecord.h"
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

	if(a.path.isEmpty()) return true;		// then it is not deleted either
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

// The catalog may say so, but that was some time ago
bool Checker::isReadable(const Copy &copy)
{
	QFile file(copy.path);

	if((file.size() == 0) || !file.open(QIODevice::ReadOnly) || file.read(4096).isEmpty()) return false;
	return file.seek(qMax<qint64>(0, file.size() - 4096)) && !file.read(4096).isEmpty();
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
