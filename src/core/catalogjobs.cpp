// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "catalogjobs.h"

#include "entryrecord.h"
#include "thumbnailrecord.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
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
	const qint64 total = pragmaValue(db, "freelist_count");
	JobProgress	 state;

	state.step = QCoreApplication::translate("CompactJob", "Making the file smaller");
	for(qint64 left = total; (left > 0) && !job.isCancelled();) {
		state.fraction = static_cast<double>(total - left) / total;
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

	query.prepare("SELECT id, filename, generictype FROM Entry WHERE id > ? AND id <= ? AND status = 0 AND generictype IN (" + types.join(", ") + ")");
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
			if(mAfter.changes(mBefore, query.value(1).toString(), static_cast<FileType::Generic>(query.value(2).toInt())) & CatalogSettings::Larger) files << query.value(0).toLongLong();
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

// The files with these numbers, in a transaction
bool ShrinkJob::shrink(DataBase &db, DataBase::Id after, DataBase::Id last, qint64 &files)
{
	QList<Picture>		pictures;
	QList<DataBase::Id> removed;
	QSqlQuery			query = db.newQuery();
	QStringList			types;

	for(FileType::Generic group : FileType::groups()) if(CatalogSettings::uses(group) != 0) types << QString::number(static_cast<int>(group));
	query.setForwardOnly(true);
	query.prepare("SELECT p.id, p.entry, p.kind, p.position, p.timems, p.width, p.height, e.filename, e.generictype, e.curated FROM Entry e JOIN Preview p ON p.entry = e.id "
				  "WHERE e.id > ? AND e.id <= ? AND e.generictype IN (" + types.join(", ") + ") ORDER BY e.id, p.kind, p.position");
	query.addBindValue(after);
	query.addBindValue(last);
	if(!query.exec()) return false;

	QList<Picture> file;
	QString		   name;
	int			   type	   = 0;
	bool		   curated = false;
	const auto	   take	   = [&] {
		const FileType::Generic group = static_cast<FileType::Generic>(type);
		if(file.isEmpty() || (mBefore && !(mAfter.changes(*mBefore, name, group) & CatalogSettings::Smaller))) return;
		const MediaSettings now	 = mAfter.media(name, group);
		const bool			less = mBefore && (now.quality < mBefore->media(name, group).quality);

		// Fewer pictures of a film: spread over it as before. Those that somebody chose stay,
		// and so does the one that is shown for the film.
		QList<int> frames;
		qint64	   title = 0;
		for(int i = 0; i < file.size(); i++) {
			if(file.at(i).preview.kind == MediaPreview::Frame) frames << i;
			if(file.at(i).preview.kind == MediaPreview::Thumb) title = file.at(i).preview.timeMs;
		}
		QSet<int> gone;
		if(!curated && (frames.size() > now.framesPerVideo)) {
			QList<int> kept;
			for(int i = 1; i <= now.framesPerVideo; i++) kept << qRound(static_cast<double>(i) * (frames.size() + 1) / (now.framesPerVideo + 1)) - 1;
			if(title > 0) {
				QList<qint64> all, times;
				for(int frame : std::as_const(frames)) all << file.at(frame).preview.timeMs;
				for(int frame : std::as_const(kept)) times << all.at(frame);
				const int shown = ThumbnailRecord::nearest(all, title);
				if(!kept.contains(shown)) kept[ThumbnailRecord::nearest(times, all.at(shown))] = shown;
			}
			for(int i = 0; i < frames.size(); i++) if(!kept.contains(i)) gone << frames.at(i);
		}

		int	 position = 0;
		bool touched  = !gone.isEmpty();
		for(int i = 0; i < file.size(); i++) {
			Picture &picture = file[i];
			if(gone.contains(i)) {
				removed << picture.id;
				continue;
			}
			picture.position = (gone.isEmpty() || (picture.preview.kind != MediaPreview::Frame)) ? picture.preview.position : position++;
			picture.limit	 = (picture.preview.kind == MediaPreview::Thumb) ? now.thumbSize : (picture.preview.kind == MediaPreview::Frame) ? now.frameSize : now.previewSize;
			picture.quality	 = now.quality;
			picture.tooLarge = qMax(picture.preview.size.width(), picture.preview.size.height()) > picture.limit;
			picture.again	 = picture.tooLarge || less;
			touched			 = touched || picture.again;
			if(picture.again || (picture.position != picture.preview.position)) pictures << picture;
		}
		if(touched) files++;
	};
	while(query.next()) {
		Picture picture;
		picture.id				 = query.value(0).toLongLong();
		picture.entry			 = query.value(1).toLongLong();
		picture.preview.kind	 = static_cast<MediaPreview::Kind>(query.value(2).toInt());
		picture.preview.position = query.value(3).toInt();
		picture.preview.timeMs	 = query.value(4).toLongLong();
		picture.preview.size	 = QSize(query.value(5).toInt(), query.value(6).toInt());
		if(!file.isEmpty() && (file.constFirst().entry != picture.entry)) {
			take();
			file.clear();
		}
		name	= query.value(7).toString();
		type	= query.value(8).toInt();
		curated = query.value(9).toInt() > 0;
		file << picture;
	}
	if(query.lastError().isValid()) return false;
	take();
	query.finish();

	query.prepare("SELECT image FROM Preview WHERE id = ?");
	for(Picture &picture : pictures) {
		query.bindValue(0, picture.id);
		if(!query.exec() || !query.next()) return false;
		picture.preview.jpeg = ThumbnailRecord::jpeg(&db, picture.entry, picture.preview.kind, picture.preview.position, query.value(0).toByteArray());
		query.finish();
	}

	QThreadPool pool;
	for(Picture &picture : pictures) {
		picture.changed = (picture.position != picture.preview.position);
		if(!picture.again) continue;
		pool.start([&picture] {
			const QImage image = QImage::fromData(picture.preview.jpeg);
			if(image.isNull()) return;		// damaged: stays as it is
			const MediaPreview smaller = MediaReader::makePreview(image, picture.preview.kind, picture.limit, picture.quality);
			if(smaller.jpeg.isEmpty() || (!picture.tooLarge && (smaller.jpeg.size() >= picture.preview.jpeg.size()))) return;
			picture.preview.jpeg = smaller.jpeg;
			picture.preview.size = smaller.size;
			picture.changed		 = true;
		});
	}
	pool.waitForDone();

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
	}
	return true;
}

Job::Result ShrinkJob::work()
{
	const int	page = 50;		// all their pictures are in memory, and others wait for the catalog
	DataBase	db;
	JobProgress state;

	state.step = tr("Making previews smaller");
	report(state, true);
	db.setFile(mCatalog);
	if(!db.init() || !db.open()) return fail(db.errorText());
	const QString error = tr("The catalog cannot be written.");
	QSqlQuery	  query = db.newQuery();
	if(!query.exec("SELECT max(id) FROM Entry") || !query.next()) return fail(error);
	const DataBase::Id highest = query.value(0).toLongLong();
	query.finish();

	for(DataBase::Id last = 0; last < highest; last += page) {
		if(isCancelled()) return Cancelled;
		qint64 files = 0;
		if(!db.beginTransaction()) return fail(error);
		if(!shrink(db, last, last + page, files) || !db.commit()) {
			db.rollback();
			return fail(error);
		}
		mFiles		  += files;
		state.count	   = mFiles;
		state.fraction = qMin(1.0, static_cast<double>(last + page) / highest);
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
	if(!releasePages(db, *this, [this](const JobProgress &progress) { report(progress); })) return fail(tr("The catalog cannot be written."));

	return isCancelled() ? Cancelled : Succeeded;
}

EncryptJob::EncryptJob(const QString &catalog, const QString &target, const QString &password, const QString &newPassword, QObject *parent) : Job(parent), mCatalog(catalog), mPassword(password), mNewPassword(newPassword)
{
	mWritten = QFileInfo(target).absoluteDir().filePath(QUuid::createUuid().toString(QUuid::Id128).left(8) + ".new");		// as DataBase::create()
}

Job::Result EncryptJob::work()
{
	DataBase	db;
	JobProgress state;

	state.step = tr("Copying and encrypting");
	report(state, true);
	db.setFile(mCatalog);
	if(!db.init() || !db.open(mPassword)) return fail(db.errorText());

	const qint64 size = QFileInfo(mCatalog).size(), room = QStorageInfo(QFileInfo(mWritten).path()).bytesAvailable();
	if((room >= 0) && (room < size + size / 20)) return fail(tr("There is not enough room for a second file of this size."));

	const bool ok = db.writeEncrypted(mWritten, mPassword, mNewPassword, [this, &state](double fraction) {
		state.fraction = fraction;
		report(state);
		return !isCancelled();
	});
	if(ok && isCancelled()) QFile::remove(mWritten);
	if(isCancelled()) return Cancelled;
	return ok ? Succeeded : fail(db.errorText());
}
