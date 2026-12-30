// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "catalogjobs.h"

#include "entryrecord.h"
#include "thumbnailrecord.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QLocale>
#include <QSqlError>
#include <QStorageInfo>
#include <QThreadPool>
#include <QSet>
#include <QUuid>
#include <QVariant>

#include <algorithm>
#include <functional>

typedef std::function<void(const JobProgress &)> ReportFunction;

static qint64 pragmaValue(DataBase &db, const QString &name)
{
	QSqlQuery query = db.newQuery();

	return (query.exec("PRAGMA " + name) && query.next()) ? query.value(0).toLongLong() : 0;
}

// Returns free pages to the file system in small steps
static bool releasePages(DataBase &db, const Job &job, const ReportFunction &report)
{
	const qint64  total = pragmaValue(db, "freelist_count"), page = pragmaValue(db, "page_size");
	const QLocale locale;
	JobProgress	  state;

	for(qint64 left = total; (left > 0) && !job.isCancelled();) {
		state.fraction = static_cast<double>(total - left) / total;
		state.step	   = QCoreApplication::translate("CompactJob", "Making the file smaller, %1 of %2 freed").arg(locale.formattedDataSize((total - left) * page, 1), locale.formattedDataSize(total * page, 1));
		report(state);

		// Qt only does the first step of this statement, which frees one page.
		// Many of them in one transaction, or each would wait for the disk.
		QSqlQuery query = db.newQuery();
		if(!db.beginTransaction()) return false;
		query.prepare("PRAGMA incremental_vacuum(1)");
		for(qint64 i = qMin<qint64>(left, 2000); i > 0; i--) {
			if(!query.exec()) {
				db.rollback();
				return false;
			}
		}
		query.finish();
		if(!db.commit()) return false;

		const qint64 now = pragmaValue(db, "freelist_count");
		if(now >= left) break;
		left = now;
	}

	return true;
}

// Within a transaction, so that it stays true until the end of it
bool RemoveJob::isMeant(DataBase &db, bool &same) const
{
	QSqlQuery query = db.newQuery();

	query.prepare("SELECT token, name FROM Folder WHERE id = ? AND parent IS NULL");
	query.addBindValue(mMedium);
	if(!query.exec()) return false;
	// one made by an older version may have none
	same = query.next() && (mToken.isEmpty() ? (query.value(1).toString() == mName) : (query.value(0).toString() == mToken));
	return true;
}

Job::Result RemoveJob::work()
{
	DataBase db;

	db.setFile(mCatalog);
	if(!db.init() || !db.open()) return fail(db.errorText());

	JobProgress state;
	state.step = tr("Removing entries");
	report(state, true);

	const QString	   error = tr("The catalog cannot be written.");
	const QString	   gone	 = tr("The medium \"%1\" is no longer in the catalog as it was, another program has changed it.").arg(mName);
	bool			   same	 = false;
	QList<DataBase::Id> folders;
	QSqlQuery			query = db.newQuery();

	if(!db.beginTransaction()) return fail(error);
	const bool known = isMeant(db, same);
	if(!known || !same) {
		db.rollback();
		return fail(known ? gone : error);
	}

	query.prepare("WITH RECURSIVE Tree (id) AS (SELECT ? UNION ALL SELECT f.id FROM Folder f JOIN Tree t ON f.parent = t.id) SELECT id FROM Tree");
	query.addBindValue(mMedium);
	bool ok = query.exec();
	while(ok && query.next()) folders << query.value(0).toLongLong();
	query.finish();
	// the deepest first: if it stops in between, no folder is without its parent
	std::reverse(folders.begin(), folders.end());

	// folder by folder, so that it can be cancelled in between
	QSqlQuery entries = db.newQuery();
	entries.prepare("DELETE FROM Entry WHERE folder = ?");
	state.total = folders.size();
	int  deleted = 0;
	bool partly  = false;
	for(qsizetype i = 0; ok && (i < folders.size()) && !isCancelled(); i++) {
		entries.bindValue(0, folders.at(i));
		ok = entries.exec();
		deleted += entries.numRowsAffected();
		state.count = i + 1;
		report(state);
		if(!ok || (deleted < mPortion)) continue;

		// Millions of files at once would need a lot of memory. From now on names are
		// missing, "Refresh medium" would have to look for them.
		deleted = 0;
		if(!partly) {
			query.prepare("UPDATE Medium SET scanned = 0 WHERE folder = ?");
			query.addBindValue(mMedium);
			ok = query.exec();
		}
		partly = true;
		ok	   = ok && db.commit() && db.beginTransaction() && isMeant(db, same) && same;
	}

	if(ok && !isCancelled()) {
		query.prepare("DELETE FROM Folder WHERE id = ?");
		query.addBindValue(mMedium);
		ok = query.exec();
	}

	if(isCancelled()) {
		db.rollback();
		return Cancelled;
	}
	if(!ok || !db.commit()) {
		db.rollback();
		return fail(same ? error : gone);
	}

	// the medium is gone now, whatever happens to the file size
	emit removed();
	releasePages(db, *this, [this](const JobProgress &progress) { report(progress); });

	return Succeeded;
}

Job::Result OutdateJob::work()
{
	const int	page = 5000;
	DataBase	db;
	JobProgress state;
	QStringList types;

	for(FileType::Generic group : FileType::groups()) if(CatalogSettings::uses(group) != 0) types << QString::number(static_cast<int>(group));
	state.step = tr("Looking for files that get larger previews");
	report(state, true);

	db.setFile(mCatalog);
	if(!db.init() || !db.open()) return fail(db.errorText());
	const QString error = tr("The catalog cannot be written.");
	QSqlQuery	  query = db.newQuery(), mark = db.newQuery();
	query.setForwardOnly(true);
	if(!query.exec("SELECT max(id) FROM Entry") || !query.next()) return fail(error);
	const DataBase::Id highest = query.value(0).toLongLong();
	query.finish();

	query.prepare("SELECT id, filename, generictype, curated FROM Entry WHERE id > ? AND id <= ? AND status = 0 AND generictype IN (" + types.join(", ") + ")");
	mark.prepare(QString("UPDATE Entry SET status = %1 WHERE id = ? AND status = 0").arg(static_cast<int>(EntryRecord::ES_OUTDATED)));
	for(DataBase::Id last = 0; last < highest; last += page) {
		if(isCancelled()) return Cancelled;
		// reads and writes in one go: numbers of removed files are given again
		if(!db.beginTransaction()) return fail(error);
		QList<DataBase::Id> files;
		query.bindValue(0, last);
		query.bindValue(1, last + page);
		bool ok = query.exec();
		while(ok && query.next()) {
			if(mAfter.changes(mBefore, query.value(1).toString(), static_cast<FileType::Generic>(query.value(2).toInt()), query.value(3).toInt() > 0) & CatalogSettings::Larger) files << query.value(0).toLongLong();
		}
		ok = ok && !query.lastError().isValid();
		query.finish();
		for(qsizetype i = 0; ok && (i < files.size()); i++) {
			mark.bindValue(0, files.at(i));
			ok = mark.exec();
		}
		if(!ok || !db.commit()) {
			db.rollback();
			return fail(error);
		}
		mFiles		  += files.size();
		state.count	   = mFiles;
		state.fraction = qMin(1.0, static_cast<double>(last + page) / highest);
		report(state);
	}

	return Succeeded;
}

struct ShrinkJob::Picture {
	DataBase::Id id	   = 0;
	DataBase::Id entry = 0;
	MediaPreview preview;
	int			 position = 0;			// from now on
	int			 limit	  = 0;
	int			 quality  = 0;
	bool		 tooLarge = false;
	bool		 again	  = false;		// has to be compressed again
	bool		 changed  = false;
};

// What has to be done with the pictures of a file
bool ShrinkJob::take(DataBase &db, DataBase::Id entry, QList<Picture> &pictures, QList<DataBase::Id> &removed, qint64 &bytes) const
{
	QSqlQuery query = db.newQuery();

	query.prepare("SELECT filename, generictype, curated FROM Entry WHERE id = ?");
	query.addBindValue(entry);
	if(!query.exec()) return false;
	if(!query.next()) return true;		// removed meanwhile
	const QString			name   = query.value(0).toString();
	const FileType::Generic type   = static_cast<FileType::Generic>(query.value(1).toInt());
	const bool				chosen = query.value(2).toInt() > 0;
	query.finish();
	if((CatalogSettings::uses(type) == 0) || (mBefore && !(mAfter.changes(*mBefore, name, type, chosen) & CatalogSettings::Smaller))) return true;
	const MediaSettings now	 = mAfter.media(name, type);
	const bool			less = !mBefore || (now.quality < mBefore->media(name, type).quality);

	QList<Picture> file;
	query.prepare("SELECT id, kind, position, timems, width, height FROM Preview WHERE entry = ? ORDER BY kind, position");
	query.addBindValue(entry);
	if(!query.exec()) return false;
	while(query.next()) {
		Picture picture;
		picture.id				 = query.value(0).toLongLong();
		picture.entry			 = entry;
		picture.preview.kind	 = static_cast<MediaPreview::Kind>(query.value(1).toInt());
		picture.preview.position = query.value(2).toInt();
		picture.preview.timeMs	 = query.value(3).toLongLong();
		picture.preview.size	 = QSize(query.value(4).toInt(), query.value(5).toInt());
		picture.position		 = picture.preview.position;
		picture.limit			 = (picture.preview.kind == MediaPreview::Thumb) ? now.thumbSize : (picture.preview.kind == MediaPreview::Frame) ? now.frameSize : now.previewSize;
		picture.quality			 = now.quality;
		picture.tooLarge		 = qMax(picture.preview.size.width(), picture.preview.size.height()) > picture.limit;
		picture.again			 = picture.tooLarge || less;
		file << picture;
	}
	if(query.lastError().isValid()) return false;
	query.finish();

	// Fewer pictures of a film: spread over it as before, the one that is shown for it stays
	QList<int>			frames;
	QList<DataBase::Id> gone;
	qint64				title = 0;
	for(int i = 0; i < file.size(); i++) {
		if(file.at(i).preview.kind == MediaPreview::Frame) frames << i;
		if(file.at(i).preview.kind == MediaPreview::Thumb) title = file.at(i).preview.timeMs;
	}
	QSet<int> kept;
	const bool fewer = !chosen && (frames.size() > now.framesPerVideo);
	if(fewer) {
		QList<int> places;
		for(int i = 1; i <= now.framesPerVideo; i++) places << qRound(static_cast<double>(i) * (frames.size() + 1) / (now.framesPerVideo + 1)) - 1;
		if(title > 0) {
			QList<qint64> all, times;
			for(int frame : std::as_const(frames)) all << file.at(frame).preview.timeMs;
			for(int place : std::as_const(places)) times << all.at(place);
			const int shown = ThumbnailRecord::nearest(all, title);
			if(!places.contains(shown)) places[ThumbnailRecord::nearest(times, all.at(shown))] = shown;
		}
		for(int place : std::as_const(places)) kept << frames.at(place);
	}

	bool readable = true;
	query.prepare("SELECT image FROM Preview WHERE id = ?");
	for(int i = 0; i < file.size(); i++) {
		Picture	  &picture = file[i];
		const bool stays   = !fewer || (picture.preview.kind != MediaPreview::Frame) || kept.contains(i);
		if(!stays || !(picture.again || fewer)) continue;
		query.bindValue(0, picture.id);
		if(!query.exec() || !query.next()) return false;
		picture.preview.jpeg = ThumbnailRecord::jpeg(&db, entry, picture.preview.kind, picture.preview.position, query.value(0).toByteArray());
		query.finish();
		bytes += picture.preview.jpeg.size();
		readable = readable && !picture.preview.jpeg.isEmpty();
	}

	int position = 0;
	for(int i = 0; i < file.size(); i++) {
		Picture &picture = file[i];
		// one of them is damaged: then the others are not given up for it
		if(fewer && readable && (picture.preview.kind == MediaPreview::Frame)) {
			if(!kept.contains(i)) {
				removed << picture.id;
				continue;
			}
			picture.position = position++;
		}
		if(!picture.preview.jpeg.isEmpty()) pictures << picture;
	}
	return true;
}

// As many of the files as it is good to have in memory, and to let others wait for. In a transaction.
bool ShrinkJob::shrink(DataBase &db, const QList<DataBase::Id> &entries, qsizetype &next)
{
	const qint64		most = 16 * 1024 * 1024;
	QList<Picture>		pictures;
	QList<DataBase::Id> removed;
	QSet<DataBase::Id>	touched;
	qint64				bytes = 0;

	for(int files = 0; (next < entries.size()) && (files < 50) && (bytes < most) && !isCancelled(); files++) {
		const qsizetype gone = removed.size();
		if(!take(db, entries.at(next), pictures, removed, bytes)) return false;
		if(removed.size() > gone) touched << entries.at(next);
		next++;
	}

	QThreadPool pool;
	for(Picture &picture : pictures) {
		picture.changed = (picture.position != picture.preview.position);
		if(!picture.again) continue;
		pool.start([&picture, all = !mBefore] {
			const QImage image = QImage::fromData(picture.preview.jpeg);
			if(image.isNull()) return;		// damaged: stays as it is
			const MediaPreview smaller = MediaReader::makePreview(image, picture.preview.kind, picture.limit, picture.quality);
			const qsizetype	   before  = picture.preview.jpeg.size();
			// the same quality once more gives about the same size, and only costs some of it
			if(smaller.jpeg.isEmpty() || (!picture.tooLarge && (smaller.jpeg.size() >= (all ? before * 85 / 100 : before)))) return;
			picture.preview.jpeg = smaller.jpeg;
			picture.preview.size = smaller.size;
			picture.changed		 = true;
		});
	}
	pool.waitForDone();

	QSqlQuery query = db.newQuery();
	query.prepare("DELETE FROM Preview WHERE id = ?");
	for(DataBase::Id id : std::as_const(removed)) {
		query.bindValue(0, id);
		if(!query.exec()) return false;
	}
	// in their order, so that each position is free by then
	query.prepare("UPDATE Preview SET position = ?, width = ?, height = ?, image = ? WHERE id = ?");
	for(const Picture &picture : std::as_const(pictures)) {
		if(!picture.changed) continue;
		query.bindValue(0, picture.position);
		query.bindValue(1, picture.preview.size.width());
		query.bindValue(2, picture.preview.size.height());
		query.bindValue(3, ThumbnailRecord::stored(&db, picture.entry, picture.preview.kind, picture.position, picture.preview.jpeg));
		query.bindValue(4, picture.id);
		if(!query.exec()) return false;
		touched << picture.entry;
	}
	mFiles += touched.size();
	return true;
}

Job::Result ShrinkJob::work()
{
	const int			page = 5000;
	DataBase			db;
	JobProgress			state;
	QList<DataBase::Id> entries;

	state.step = tr("Making previews smaller");
	report(state, true);
	db.setFile(mCatalog);
	if(!db.init() || !db.open()) return fail(db.errorText());
	const QString error = tr("The catalog cannot be written.");
	QSqlQuery	  query = db.newQuery();
	query.setForwardOnly(true);
	if(!query.exec("SELECT max(id) FROM Entry") || !query.next()) return fail(error);
	const DataBase::Id highest = query.value(0).toLongLong();
	query.finish();

	// the pictures of all others need not even be looked at
	query.prepare("SELECT id, filename, generictype, curated FROM Entry WHERE id > ? AND id <= ?");
	for(DataBase::Id last = 0; last < highest; last += page) {
		if(isCancelled()) return Cancelled;
		query.bindValue(0, last);
		query.bindValue(1, last + page);
		if(!query.exec()) return fail(error);
		while(query.next()) {
			const FileType::Generic type = static_cast<FileType::Generic>(query.value(2).toInt());
			if(CatalogSettings::uses(type) == 0) continue;
			if(!mBefore || (mAfter.changes(*mBefore, query.value(1).toString(), type, query.value(3).toInt() > 0) & CatalogSettings::Smaller)) entries << query.value(0).toLongLong();
		}
		if(query.lastError().isValid()) return fail(error);
		query.finish();
	}

	for(qsizetype next = 0; next < entries.size();) {
		if(isCancelled()) return Cancelled;
		if(!db.beginTransaction()) return fail(error);
		if(!shrink(db, entries, next) || !db.commit()) {
			db.rollback();
			return fail(error);
		}
		state.count	   = mFiles;
		state.fraction = static_cast<double>(next) / entries.size();
		report(state);
	}

	releasePages(db, *this, [this](const JobProgress &progress) { report(progress); });
	return Succeeded;
}

Job::Result CompactJob::work()
{
	DataBase db;

	db.setFile(mCatalog);
	if(!db.init() || !db.open()) return fail(db.errorText());

	QElapsedTimer timer;
	timer.start();
	const qint64 page = pragmaValue(db, "page_size");
	mBefore = pragmaValue(db, "page_count") * page;
	if(!releasePages(db, *this, [this](const JobProgress &progress) { report(progress); })) return fail(tr("The catalog cannot be written."));
	mAfter	 = pragmaValue(db, "page_count") * page;
	mUnused	 = pragmaValue(db, "freelist_count") * page;
	mSeconds = timer.elapsed() / 1000;

	return isCancelled() ? Cancelled : Succeeded;
}

EncryptJob::EncryptJob(const QString &catalog, const QString &target, const QString &password, const QString &newPassword, QObject *parent) : Job(parent), mCatalog(catalog), mTarget(target), mPassword(password), mNewPassword(newPassword)
{
	mWritten = QFileInfo(target).absoluteDir().filePath(QUuid::createUuid().toString(QUuid::Id128).left(8) + ".new");		// as DataBase::create()
}

Job::Result EncryptJob::work()
{
	DataBase	db, lock;
	JobProgress state;

	state.step = tr("Copying and encrypting");
	report(state, true);
	db.setFile(mCatalog);
	if(!db.init() || !db.open(mPassword)) return fail(db.errorText());
	// its key is known by now
	lock.setFile(mCatalog);
	if(!lock.init() || !lock.open() || !lock.beginTransaction()) return fail(tr("The catalog is in use by another program."));

	const qint64 size = QFileInfo(mCatalog).size(), room = QStorageInfo(QFileInfo(mWritten).path()).bytesAvailable();
	if((room >= 0) && (room < size + size / 20)) return fail(tr("There is not enough room for a second file of this size."));

	const bool ok = db.writeEncrypted(mWritten, mPassword, mNewPassword, [this, &state](double fraction) {
		state.fraction = fraction;
		report(state);
		return !isCancelled();
	});
	if(!ok) return isCancelled() ? Cancelled : fail(db.errorText());

	db.forgetPassword();		// the old one
	db.close();
	QString	   error;
	const bool same = (QFileInfo(mTarget) == QFileInfo(mCatalog));
	lock.rollback();
	lock.close();
	if(DataBase::exchange(mWritten, mTarget, same, [this] { return !isCancelled(); }, error)) return Succeeded;

	DataBase::forgetPassword(mWritten);
	QFile::remove(mWritten);
	return error.isEmpty() ? Cancelled : fail(error);
}
