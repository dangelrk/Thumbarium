// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "originaljob.h"

#include "filmrecord.h"
#include "catalogsettings.h"
#include "entryrecord.h"
#include "folderlisting.h"
#include "mediareader.h"
#include "originalfile.h"
#include "scanjob.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QVariant>

#include <algorithm>

QString OriginalJob::title() const
{
	switch(mAction) {
		case Rename: return tr("Renaming original");
		case Copy:	 return tr("Copying originals");
		default:	 return tr("Deleting originals");
	}
}

// There may be a copy of the disk, so all drives are asked, once for each medium
static QString locate(const MediumRecord &medium, QString &problem)
{
	const QList<MediumRecord::Place> places = medium.locateOnce();

	if(places.isEmpty()) {
		problem = OriginalJob::tr("its medium is not connected");
	} else if(places.constFirst().match != MediumRecord::Same) {
		problem = OriginalJob::tr("it is not certain that this is its medium. Please refresh it once, then it gets a file by which it is recognized, unless that is turned off in the settings of the catalog or the medium cannot be written");
	} else if(places.size() > 1) {
		problem = OriginalJob::tr("its medium is there several times, please disconnect the copies");
	} else {
		return QDir(places.constFirst().path).absolutePath();
	}
	return QString();
}

// Another disk may have got the same drive letter in the meantime
bool OriginalJob::isThere(const Medium &medium) const
{
	return QDir(medium.root).exists() && (medium.now.matchSerials(medium.now.at(medium.root)) == MediumRecord::Same);
}

// The place of the original, if it is there and still what the catalog knows
QString OriginalJob::pathOf(DataBase &db, const File &file, QString &problem)
{
	QSqlQuery query = db.newQuery();

	query.prepare("SELECT 1 FROM Entry WHERE id = ? AND folder = ? AND filename = ? AND filesize = ? AND mtime = ?");
	query.addBindValue(file.ref.id);
	query.addBindValue(file.ref.folder);
	query.addBindValue(file.ref.name);
	query.addBindValue(file.size);
	query.addBindValue(file.modified);
	if(!query.exec()) {
		problem = tr("the catalog cannot be read");
		return QString();
	}
	if(!query.next()) {
		problem = tr("the catalog has changed in the meantime");
		return QString();
	}

	QStringList	 path;
	DataBase::Id folder = file.ref.folder;
	query.prepare("SELECT parent, name FROM Folder WHERE id = ?");
	while(true) {
		query.bindValue(0, folder);
		if(!query.exec() || !query.next() || (path.size() > 1000)) {
			problem = tr("the catalog cannot be read");
			return QString();
		}
		if(query.value(0).isNull()) break;		// the medium itself, its name is made up
		path.prepend(query.value(1).toString());
		folder = query.value(0).toLongLong();
	}
	query.finish();

	if(!mMedia.contains(folder)) {
		MediumRecord record;
		Medium		 medium;
		if(record.load(&db, folder)) medium.root = locate(record, medium.problem);
		else						 medium.problem = tr("the catalog does not know where its medium is, please refresh it once");
		if(!medium.root.isEmpty()) medium.now = record.at(medium.root);

		// Two media with the same file: only the serial number of a local disk can tell
		// which one it is
		const QString serial = record.serials[MediumRecord::thisSystem()];
		if(!record.mark.isEmpty() && (serial.isEmpty() || (serial != medium.now.serials[MediumRecord::thisSystem()]))) {
			query.prepare("SELECT 1 FROM Medium WHERE mark = ? AND folder <> ?");
			query.addBindValue(record.mark);
			query.addBindValue(folder);
			if(!query.exec() || query.next()) {
				medium.root.clear();
				medium.problem = tr("another medium in the catalog has the same file \"%1\". If one is a copy, please delete this file there and refresh the copy, then it gets its own").arg(record.markName);
			}
			query.finish();
		}
		mMedia.insert(folder, medium);
	}
	mCurrent = folder;
	Medium &medium = mMedia[folder];
	if(!medium.problem.isEmpty()) {
		problem = medium.problem;
		return QString();
	}
	// with thousands of files not for each of them; each is looked at itself anyway
	if(!medium.seen.isValid() || (medium.seen.elapsed() > 500)) {
		if(!isThere(medium)) {
			problem = tr("its medium is not connected");
			return QString();
		}
		medium.seen.start();
	}
	if(!FolderListing::isReachable(path.join('/') + '/' + file.ref.name)) {
		problem = tr("Windows cannot open files or folders whose names end with a dot");
		return QString();
	}

	const QString	result = FolderListing::filePath(medium.root, (path << file.ref.name).join('/'));
	const QFileInfo info(result);
	if(!info.isFile()) {
		problem = tr("it no longer exists on the medium");
		return QString();
	}
	const FolderListing::File now{info.fileName(), info.size(), info.lastModified().toSecsSinceEpoch()};
	// Whole hours can come from FAT and daylight saving time, or from another file
	const std::optional<bool> same = !FolderListing::isSame(file.size, file.modified, now) ? false : (qAbs(file.modified - now.modified) <= 2) ? true : isSameContent(db, file, result);
	if(!same) {
		problem = tr("its time has moved and the catalog does not know its content, so it is not certain that it is the same file");
		return QString();
	}
	if(!*same) {
		problem = tr("it has changed since it was read, please refresh the medium first");
		return QString();
	}
	return result;
}

// Nothing if it cannot be told
std::optional<bool> OriginalJob::isSameContent(DataBase &db, const File &file, const QString &path) const
{
	QSqlQuery query = db.newQuery();
	QFile	  original(path);

	query.prepare("SELECT fingerprint FROM Entry WHERE id = ?");
	query.addBindValue(file.ref.id);
	if(!query.exec() || !query.next() || query.value(0).toByteArray().isEmpty() || !original.open(QIODevice::ReadOnly)) return std::nullopt;
	const QByteArray		known = query.value(0).toByteArray();
	const QList<QByteArray> found = MediaReader::fingerprints(&original);
	return std::any_of(found.cbegin(), found.cend(), [&](const QByteArray &one) { return !one.isEmpty() && (db.cipher().hash(one) == known); });
}

Job::Result OriginalJob::work()
{
	DataBase db;

	db.setFile(mCatalog);
	if(!db.init() || !db.open()) return fail(db.errorText());

	JobProgress state;
	qint64		bytes = 0, total = 0;
	state.step	= title();
	state.total = mFiles.size();
	for(const File &file : std::as_const(mFiles)) total += file.size;
	report(state, true);

	for(const File &file : std::as_const(mFiles)) {
		if(isCancelled()) return Cancelled;
		state.item = file.ref.name;
		report(state);

		QString		  problem;
		const QString path = pathOf(db, file, problem);
		if(problem.isEmpty()) {
			switch(mAction) {
				case Rename:
					problem = rename(db, file, path);
					break;
				case Copy: {
					const qint64  before = bytes;
					const QString name	 = OriginalFile::copy(path, mTarget, [this] { return isCancelled(); }, [&](qint64 more) {
						bytes += more;
						if(total > 0) state.fraction = qMin(1.0, static_cast<double>(bytes) / total);
						report(state);
					}, problem);
					if(name.isEmpty() && problem.isEmpty()) return Cancelled;
					bytes = before;		// counted below
					break;
				}
				case Trash:
					problem = trash(db, file, path);
					break;
				case Delete: {
					QFile original(path);
					if(!original.remove()) problem = original.errorString();
					else				   problem = remove(db, file, path);
					break;
				}
			}
		}
		bytes += file.size;
		if(!mWithoutTrash.isEmpty() && (mWithoutTrash.constLast().ref.id == file.ref.id)) {
			state.count++;
			continue;
		}
		if(problem.isEmpty()) {
			mDone++;
		} else {
			mProblems << file.ref.name + ": " + problem;
			state.errors++;
		}
		state.count++;
		report(state);
	}
	return Succeeded;
}

// The name in the catalog and that of the file change together, or not at all
QString OriginalJob::rename(DataBase &db, const File &file, const QString &path)
{
	const QString name	  = OriginalFile::storedName(mTarget);
	const QString problem = OriginalFile::originalProblem(name);
	const QString broken  = tr("the catalog cannot be written, nothing was changed");
	if(!problem.isEmpty()) return problem;
	if(name == file.ref.name) return QString();

	bool	  same	= false;
	QSqlQuery query = db.newQuery();
	const auto back = [&db](const QString &text) {
		db.rollback();
		return text;
	};
	if(!db.beginTransaction()) return broken;
	if(!file.ref.check(&db, same)) return back(broken);
	if(!same) return back(tr("the catalog has changed in the meantime"));

	query.prepare("SELECT 1 FROM Entry WHERE folder = ? AND filename = ? AND id <> ?");
	query.addBindValue(file.ref.folder);
	query.addBindValue(name);
	query.addBindValue(file.ref.id);
	if(!query.exec()) return back(broken);
	if(query.next()) {
		query.finish();
		return back(tr("the catalog already has a file of this name, if it no longer exists please refresh the medium"));
	}
	query.prepare("UPDATE Entry SET filename = ? WHERE id = ?");
	query.addBindValue(name);
	query.addBindValue(file.ref.id);
	if(!query.exec()) return back(broken);
	if((FileType::fromFileName(name) == FileType::GT_VIDEO) && !FilmRecord::store(&db, file.ref.id, name)) return back(broken);

	// Another suffix can mean another type and other settings
	if(FileType::suffix(name) != FileType::suffix(file.ref.name)) {
		DataBase::Id medium = file.ref.folder;
		query.prepare("WITH RECURSIVE Up (id, parent) AS (SELECT id, parent FROM Folder WHERE id = ? UNION ALL SELECT f.id, f.parent FROM Folder f JOIN Up u ON f.id = u.parent) SELECT id FROM Up WHERE parent IS NULL");
		query.addBindValue(file.ref.folder);
		if(!query.exec() || !query.next()) return back(broken);
		medium = query.value(0).toLongLong();
		query.finish();

		const bool reads = CatalogSettings::ownSelection(&db, medium).value_or(db.getSettings()->selection()).reads(name);
		query.prepare("UPDATE Entry SET generictype = ?, status = ?, error = NULL, fingerprint = NULL WHERE id = ?");
		query.addBindValue(static_cast<int>(FileType::fromFileName(name)));
		query.addBindValue(static_cast<int>(reads ? EntryRecord::ES_OUTDATED : EntryRecord::ES_OK));
		query.addBindValue(file.ref.id);
		if(!query.exec()) return back(broken);
		if(!reads) {
			if(!ScanJob::releaseCover(db, file.ref.id)) return back(broken);
			for(const char *table : {"Preview", "Detail"}) {
				query.prepare(QString("DELETE FROM %1 WHERE entry = ?").arg(table));
				query.addBindValue(file.ref.id);
				if(!query.exec()) return back(broken);
			}
		}
	}

	QString		  error;
	const QString target = FolderListing::filePath(QFileInfo(path).path(), name);
	if(!OriginalFile::rename(path, target, error)) return back(error);
	if(db.commit()) return QString();

	db.rollback();
	if(OriginalFile::rename(target, path, error)) return broken;
	return tr("it is now called \"%1\", but the catalog cannot be written. Please refresh the medium.").arg(name);
}

QString OriginalJob::trash(DataBase &db, const File &file, const QString &path)
{
	if(!OriginalFile::hasTrash(path, file.size, mRooms)) {
		mWithoutTrash << file;
		return QString();
	}
	if(OriginalFile::moveToTrash(path)) return remove(db, file, path);

	if(QFileInfo::exists(path)) {
#ifdef Q_OS_WIN
		// there is a bin, so to delete it for good is no answer
		return tr("it could not be moved to the recycle bin, perhaps another program is using it");
#else
		mWithoutTrash << file;		// other systems only tell by failing that there is none
		return QString();
#endif
	}
	if(!isThere(mMedia.value(mCurrent))) return tr("its medium is not connected");
	const QString problem = remove(db, file, path);
	return problem.isEmpty() ? tr("it is gone, but the system did not confirm that it is in the recycle bin") : problem;
}

// The original is gone, now the catalog forgets it
QString OriginalJob::remove(DataBase &db, const File &file, const QString &path)
{
	bool same = false;

	if(QFileInfo::exists(path)) return tr("the system did not delete it");
	if(db.beginTransaction()) {
		QSqlQuery query = db.newQuery();
		query.prepare("DELETE FROM Entry WHERE id = ?");
		query.addBindValue(file.ref.id);
		if(file.ref.check(&db, same) && (!same || (ScanJob::releaseCover(db, file.ref.id) && query.exec())) && db.commit()) return QString();
		db.rollback();
	}
	return tr("it is deleted, but the catalog cannot be written. Please refresh the medium.");
}
