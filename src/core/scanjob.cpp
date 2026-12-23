// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "scanjob.h"

#include "database.h"
#include "entrydetail.h"
#include "entryrecord.h"
#include "settingsrecord.h"
#include "thumbnailrecord.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QMutex>
#include <QSet>
#include <QSqlError>
#include <QThreadPool>
#include <QVariant>

#include <filesystem>

// a single file may not hold up the scan for longer
static const qint64 FileTimeout = 3 * 60 * 1000;

// rough effort of a file compared to a photo, for the progress bar
static double effort(FileType::Generic type)
{
	switch(type) {
		case FileType::GT_VIDEO:	return 12.0;
		case FileType::GT_RAWIMAGE: return 2.0;
		case FileType::GT_IMAGE:	return 1.0;
		default:					return 0.2;
	}
}

// what operating systems leave on every volume
static bool isSystemName(const QString &name)
{
	static const QSet<QString> names = {
		"$recycle.bin", "system volume information", "recycler", "lost+found", ".trashes", ".spotlight-v100", ".fseventsd",
		".temporaryitems", ".documentrevisions-v100", ".ds_store", "thumbs.db", "desktop.ini"
	};

	return name.startsWith("._") || name.startsWith(".Trash-") || names.contains(name.toLower());
}

// macOS and Windows may spell the same umlaut with different code points
static QString key(const QString &name)
{
	return name.normalized(QString::NormalizationForm_C);
}

static QString joined(const QString &folder, const QString &name)
{
	return folder.isEmpty() ? name : folder + '/' + name;
}

ScanJob::ScanJob(const QString &catalog, const QString &path, const QString &name, FolderRecord::Type type, QObject *parent)
	: Job(parent), mCatalog(catalog), mPath(path), mName(name), mType(type)
{
}

ScanJob::ScanJob(const QString &catalog, const QString &path, DataBase::Id medium, const ConfirmFunction &confirm, QObject *parent)
	: Job(parent), mCatalog(catalog), mPath(path), mMedium(medium), mIsNew(false), mConfirm(confirm)
{
}

QString ScanJob::title() const
{
	return mIsNew ? tr("Reading medium") : tr("Refreshing medium");
}

Job::Result ScanJob::work()
{
	DataBase db;

	db.setFile(mCatalog);
	if(!db.init() || !db.open()) return fail(db.errorText());
	mSettings = db.getSettings()->values();

	const QString root = QDir(mPath).canonicalPath();
	if(root.isEmpty()) return fail(tr("The folder %1 cannot be reached.").arg(QDir::toNativeSeparators(mPath)));
	mPath = root;

	const QString catalogPath = QFileInfo(mCatalog).canonicalFilePath();
	if(catalogPath.startsWith(mPath.endsWith('/') ? mPath : mPath + '/', Qt::CaseInsensitive)) {
		return fail(tr("The catalog itself lies in this folder. Please move it somewhere else, Thumbarium never writes to a medium."));
	}

	if(mIsNew) {
		if(db.folderExists(mName, FolderRecord::TopLevel)) return fail(tr("A medium with the name %1 already exists.").arg(mName));
	} else {
		FolderRecord folder(&db);
		if(!folder.load(mMedium)) return fail(tr("The medium is not in the catalog."));
		mName = folder.getName();
		mType = folder.getType();

		// never compare with the wrong CD, everything would look missing
		MediumRecord medium;
		if(!mAnyVolume && medium.load(&db, mMedium) && !medium.isSameVolume(MediumRecord::fromPath(mPath))) {
			return fail(tr("This is not the medium \"%1\".").arg(mName));
		}
	}

	mOptical = MediumRecord::fromPath(mPath).isOptical();

	Result res = listFolders();
	if(res == Succeeded) res = updateCatalog(db);
	if(res == Succeeded) res = readFiles(db);

	return res;
}

// Step 1: the names of all folders and files
Job::Result ScanJob::listFolders()
{
	QStringList todo = {""};
	const QDir	root(mPath);

	mState.step = tr("Listing folders");
	report(mState, true);

	while(!todo.isEmpty()) {
		DiskFolder	  folder;
		folder.path = todo.takeLast();
		const QString full	= folder.path.isEmpty() ? mPath : root.filePath(folder.path);
		QStringList	  children;

		QDirIterator it(full, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
		while(it.hasNext()) {
			it.next();
			if(isCancelled()) return Cancelled;

			const QFileInfo info = it.fileInfo();
			const QString	name = it.fileName();
			if(isSystemName(name)) continue;

			if(info.isDir()) {
				// links could lead out of the medium or in circles
				if(!info.isSymLink() && !info.isJunction()) children << joined(folder.path, name);
			} else {
				folder.files.append({name, info.size(), info.lastModified().toSecsSinceEpoch()});
				mState.count++;
				mState.item = joined(folder.path, name);
				report(mState);
			}
		}

		// Qt does not tell an empty folder from an unreadable one
		std::error_code error;
		std::filesystem::directory_iterator check(QFileInfo(full).filesystemFilePath(), error);
		if(error) {
			if(folder.path.isEmpty()) return fail(tr("The folder %1 cannot be read.").arg(QDir::toNativeSeparators(mPath)));
			mUnreadable << folder.path;
		}

		mDisk.append(folder);
		todo << children;
	}

	mSummary.unreadable = mUnreadable;

	return Succeeded;
}

bool ScanJob::isUnreadable(const QString &path) const
{
	for(const QString &folder : mUnreadable) {
		if((path == folder) || path.startsWith(folder + '/')) return true;
	}
	return false;
}

// Step 2: compare with the catalog and enter the differences, all or nothing
Job::Result ScanJob::updateCatalog(DataBase &db)
{
	struct Known {
		DataBase::Id id;
		qint64		 size;
		qint64		 modified;
		bool		 seen;
	};
	struct KnownFolder {
		DataBase::Id		  id = 0;
		QString				  path;
		bool				  seen = false;
		QHash<QString, Known> files;
	};

	QHash<QString, KnownFolder> known;		// by normalised relative path

	mState		= JobProgress();
	mState.step = tr("Comparing with the catalog");
	report(mState, true);

	// a transaction from the first read on, nobody may change it meanwhile
	if(!mIsNew) {
		QList<QPair<DataBase::Id, QString>> todo = {{mMedium, ""}};
		QSqlQuery folders = db.newQuery(), files = db.newQuery();
		folders.prepare("SELECT id, name FROM Folder WHERE parent = ?");
		files.prepare("SELECT id, filename, filesize, mtime, status FROM Entry WHERE folder = ?");

		while(!todo.isEmpty()) {
			const auto	current = todo.takeLast();
			KnownFolder folder;
			folder.id	= current.first;
			folder.path = current.second;

			folders.bindValue(0, folder.id);
			files.bindValue(0, folder.id);
			if(!folders.exec() || !files.exec()) return fail(tr("The catalog cannot be read."));
			while(folders.next()) todo.append({folders.value(0).toLongLong(), joined(folder.path, folders.value(1).toString())});
			while(files.next()) {
				folder.files.insert(key(files.value(1).toString()), {files.value(0).toLongLong(), files.value(2).toLongLong(), files.value(3).toLongLong(), false});
				const int status = files.value(4).toInt();
				if((status != EntryRecord::ES_OK) && (status != EntryRecord::ES_FAILED)) mSummary.unfinished++;
			}
			known.insert(key(folder.path), folder);
			if(isCancelled()) return Cancelled;
		}
	}

	// FAT stores the time in steps of two seconds
	const auto same = [](const Known &entry, const DiskFile &file) {
		return (entry.size == file.size) && (qAbs(entry.modified - file.modified) <= 2);
	};

	for(const DiskFolder &folder : std::as_const(mDisk)) {
		const auto it = known.find(key(folder.path));
		if(it == known.end()) {
			mSummary.added += static_cast<int>(folder.files.size());
			continue;
		}
		it->seen = true;
		for(const DiskFile &file : folder.files) {
			const auto entry = it->files.find(key(file.name));
			if(entry == it->files.end()) {
				mSummary.added++;
			} else {
				entry->seen = true;
				if(!same(*entry, file)) mSummary.changed++;
			}
		}
	}

	QList<DataBase::Id> missingFiles, missingFolders;
	for(const KnownFolder &folder : std::as_const(known)) {
		if(isUnreadable(key(folder.path)) || isUnreadable(folder.path)) continue;
		if(!folder.seen) missingFolders << folder.id;
		for(const Known &entry : folder.files) {
			if(!entry.seen) missingFiles << entry.id;
		}
	}
	mSummary.missing = static_cast<int>(missingFiles.size());

	Decision decision = KeepMissing;
	if(!mIsNew && mConfirm) decision = mConfirm(mSummary);
	if((decision == Cancel) || isCancelled()) return Cancelled;

	if(!db.beginTransaction()) return fail(tr("The catalog cannot be written."));

	const auto broken = [&]() {
		db.rollback();
		return isCancelled() ? Cancelled : fail(tr("The catalog cannot be written."));
	};

	if(mIsNew) {
		FolderRecord root(&db);
		root.setName(mName);
		root.setParent(FolderRecord::TopLevel);
		root.setType(mType);
		if(!root.save()) return broken();
		mMedium = root.getId();
		KnownFolder folder;
		folder.id = mMedium;
		known.insert("", folder);
	}

	MediumRecord medium = MediumRecord::fromPath(mPath);
	medium.folder  = mMedium;
	medium.scanned = QDateTime::currentSecsSinceEpoch();
	if(!medium.save(&db)) return broken();

	QSqlQuery addFile = db.newQuery(), changeFile = db.newQuery(), dropPreviews = db.newQuery();
	addFile.prepare("INSERT INTO Entry (filename, folder, generictype, filesize, mtime, status) VALUES (?, ?, ?, ?, ?, ?)");
	changeFile.prepare("UPDATE Entry SET filesize = ?, mtime = ?, status = ?, error = NULL, fingerprint = NULL WHERE id = ?");
	dropPreviews.prepare("DELETE FROM Preview WHERE entry = ?");

	mState.total = mDisk.size();
	mState.count = 0;
	for(const DiskFolder &folder : std::as_const(mDisk)) {		// parents come before children
		auto it = known.find(key(folder.path));
		if(it == known.end()) {
			const qsizetype slash = folder.path.lastIndexOf('/');
			FolderRecord	record(&db);
			record.setName(folder.path.mid(slash + 1));
			record.setParent(known.value(key(folder.path.left(qMax(slash, qsizetype(0))))).id);
			record.setType(FolderRecord::FR_FOLDER);
			if((record.getParent() == 0) || !record.save()) return broken();
			KnownFolder added;
			added.id = record.getId();
			it		 = known.insert(key(folder.path), added);
		}

		for(const DiskFile &file : folder.files) {
			const FileType::Generic type   = FileType::fromFileName(file.name);
			const int				status = (type == FileType::GT_UNKNOWN) ? EntryRecord::ES_OK : EntryRecord::ES_PENDING;
			const auto				entry  = it->files.constFind(key(file.name));

			if(entry == it->files.constEnd()) {
				addFile.bindValue(0, file.name);
				addFile.bindValue(1, it->id);
				addFile.bindValue(2, static_cast<int>(type));
				addFile.bindValue(3, file.size);
				addFile.bindValue(4, file.modified);
				addFile.bindValue(5, status);
				if(!addFile.exec()) return broken();
			} else if(!same(*entry, file)) {
				changeFile.bindValue(0, file.size);
				changeFile.bindValue(1, file.modified);
				changeFile.bindValue(2, status);
				changeFile.bindValue(3, entry->id);
				dropPreviews.bindValue(0, entry->id);
				if(!changeFile.exec() || !dropPreviews.exec()) return broken();
			}
		}

		mState.count++;
		mState.item = folder.path;
		report(mState);
		if(isCancelled()) return broken();
	}

	if(decision == RemoveMissing) {
		QSqlQuery dropFile = db.newQuery(), dropFolder = db.newQuery();
		dropFile.prepare("DELETE FROM Entry WHERE id = ?");
		dropFolder.prepare("DELETE FROM Folder WHERE id = ?");
		for(DataBase::Id id : std::as_const(missingFiles)) {
			dropFile.bindValue(0, id);
			if(!dropFile.exec() || isCancelled()) return broken();
		}
		for(DataBase::Id id : std::as_const(missingFolders)) {
			dropFolder.bindValue(0, id);
			if(!dropFolder.exec() || isCancelled()) return broken();
		}
	}

	if(!db.commit()) return broken();
	mDisk.clear();

	return Succeeded;
}

bool ScanJob::collectTasks(DataBase &db, QList<Task> &tasks, QList<Task> &suspects)
{
	QSqlQuery query = db.newQuery();

	// folder paths come from the catalog, so files of missing folders just fail
	query.prepare("WITH RECURSIVE Tree (id, path) AS (SELECT id, '' FROM Folder WHERE id = ? "
				  "UNION ALL SELECT f.id, t.path || f.name || '/' FROM Folder f JOIN Tree t ON f.parent = t.id) "
				  "SELECT e.id, t.path || e.filename, e.generictype, e.status FROM Entry e JOIN Tree t ON e.folder = t.id "
				  "WHERE e.status IN (1, 2, 4) ORDER BY t.path, e.filename");
	query.addBindValue(mMedium);
	if(!query.exec()) return false;

	const QDir root(mPath);
	while(query.next()) {
		const Task task{query.value(0).toLongLong(), root.filePath(query.value(1).toString()), static_cast<FileType::Generic>(query.value(2).toInt())};

		switch(query.value(3).toInt()) {
			case EntryRecord::ES_PENDING: tasks << task;	break;
			case EntryRecord::ES_WORKING: suspects << task; break;
			default: {
				MediaResult result;
				result.error = tr("Thumbarium crashed while reading this file, it is skipped");
				if(!store(db, task, result)) return false;
				mState.errors++;
			}
		}
	}

	return true;
}

bool ScanJob::setStatus(DataBase &db, const QList<Task> &tasks, int status)
{
	QSqlQuery query = db.newQuery();

	query.prepare("UPDATE Entry SET status = ? WHERE id = ?");
	for(const Task &task : tasks) {
		query.bindValue(0, status);
		query.bindValue(1, task.id);
		if(!query.exec()) return false;
	}
	return true;
}

bool ScanJob::store(DataBase &db, const Task &task, const MediaResult &result)
{
	QSqlQuery query = db.newQuery();

	query.prepare("UPDATE Entry SET status = ?, error = ?, fingerprint = ?, generictype = ? WHERE id = ?");
	query.addBindValue(result.ok ? EntryRecord::ES_OK : EntryRecord::ES_FAILED);
	query.addBindValue(result.ok ? QVariant() : QVariant(result.error));
	query.addBindValue(result.fingerprint.isEmpty() ? QVariant() : QVariant(result.fingerprint));
	query.addBindValue(static_cast<int>(result.notMedia ? FileType::GT_UNKNOWN : task.type));
	query.addBindValue(task.id);
	if(!query.exec()) return false;

	query.prepare("DELETE FROM Preview WHERE entry = ?");
	query.addBindValue(task.id);
	if(!query.exec()) return false;

	for(const MediaPreview &preview : result.previews) {
		ThumbnailRecord record(&db);
		record.setEntry(task.id);
		record.setPreview(preview);
		if(!record.save()) return false;
	}

	return result.codec.isEmpty() || EntryDetail::save(&db, task.id, result);
}

// Step 3: previews and details of everything that is still pending
Job::Result ScanJob::readFiles(DataBase &db)
{
	QList<Task> tasks, suspects;

	mState		= JobProgress();
	mState.step = tr("Reading files");
	if(!collectTasks(db, tasks, suspects)) return fail(tr("The catalog cannot be read."));

	double total = 0.0, done = 0.0;
	for(const Task &task : std::as_const(tasks)) total += effort(task.type);
	for(const Task &task : std::as_const(suspects)) total += effort(task.type);
	mState.total	= tasks.size() + suspects.size();
	mState.fraction = 0.0;
	report(mState, true);

	// one reader on a CD: the head would only jump back and forth
	const int	 threads = mOptical ? 1 : qBound(1, QThread::idealThreadCount(), 6);
	const double portion = mOptical ? 12.0 : threads * 12.0;

	for(qsizetype i = 0; i < tasks.size();) {
		QList<Task> part;
		double		size = 0.0;
		while((i < tasks.size()) && ((size < portion) || part.isEmpty())) {
			size += effort(tasks.at(i).type);
			part << tasks.at(i++);
		}
		const Result res = readPortion(db, part, threads, false, done, total);
		if(res != Succeeded) return res;
	}

	// one of these made the program crash last time: read them one by one, so
	// that a second crash shows which
	for(const Task &task : std::as_const(suspects)) {
		const Result res = readPortion(db, {task}, 1, true, done, total);
		if(res != Succeeded) return res;
	}

	return Succeeded;
}

Job::Result ScanJob::readPortion(DataBase &db, const QList<Task> &tasks, int threads, bool alone, double &done, double total)
{
	const QString readError = tr("The catalog cannot be written.");

	// the mark must be on the disk before a file can do any harm
	const int working = alone ? EntryRecord::ES_SUSPECT : EntryRecord::ES_WORKING;
	if(!setStatus(db, tasks, working)) return fail(readError);

	QList<MediaResult>	results(tasks.size());
	QList<bool>			finished(tasks.size(), false);
	QMutex				mutex;
	QString				current;
	qint64				count  = 0;
	double				effortDone = 0.0;
	int					errors = 0;
	QThreadPool			pool;

	pool.setMaxThreadCount(threads);
	for(qsizetype i = 0; i < tasks.size(); i++) {
		pool.start([&, i] {
			if(isCancelled()) return;
			{
				QMutexLocker lock(&mutex);
				current = tasks.at(i).path;
			}

			QElapsedTimer timer;
			timer.start();
			bool	   timedOut = false;
			const auto stop		= [&] {
				if(timer.elapsed() > FileTimeout) timedOut = true;
				return timedOut || isCancelled();
			};

			MediaResult result = MediaReader::read(tasks.at(i).path, tasks.at(i).type, mSettings, stop);
			if(isCancelled() && !result.ok) return;		// not its fault, stays pending
			if(timedOut && !result.ok) result.error = tr("Reading took too long");

			QMutexLocker lock(&mutex);
			if(!result.ok) errors++;
			results[i]	= result;
			finished[i] = true;
			effortDone += effort(tasks.at(i).type);
			count++;
		});
	}

	JobProgress state = mState;
	while(!pool.waitForDone(100)) {
		QMutexLocker lock(&mutex);
		state.item	   = current;
		state.count	   = mState.count + count;
		state.errors   = mState.errors + errors;
		state.fraction = (total > 0.0) ? (done + effortDone) / total : 1.0;
		lock.unlock();
		report(state);
	}

	done			+= effortDone;
	mState.count	+= count;
	mState.errors	+= errors;
	mState.item		 = current;
	mState.fraction	 = (total > 0.0) ? done / total : 1.0;

	if(!db.beginTransaction()) return fail(readError);
	for(qsizetype i = 0; i < tasks.size(); i++) {
		const bool ok = finished.at(i) ? store(db, tasks.at(i), results.at(i)) : setStatus(db, {tasks.at(i)}, EntryRecord::ES_PENDING);
		if(!ok) {
			db.rollback();
			return fail(readError);
		}
	}
	if(!db.commit()) return fail(readError);

	report(mState);

	return isCancelled() ? Cancelled : Succeeded;
}
