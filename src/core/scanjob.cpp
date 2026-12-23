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
#include <QFileInfo>
#include <QMutex>
#include <QSet>
#include <QSqlError>
#include <QThreadPool>
#include <QVariant>

#include <chrono>
#include <mutex>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <filesystem>
#endif

// a single file may not hold up the scan for longer
static const qint64 LargeFile	= 100LL * 1024 * 1024;
static const qint64 FileTimeout = 3 * 60 * 1000;

// rough effort of a file compared to a photo, for the progress bar
static double effort(FileType::Generic type)
{
	switch(type) {
		case FileType::GT_VIDEO:	return 12.0;
		case FileType::GT_RAWIMAGE:
		case FileType::GT_DOCUMENT: return 2.0;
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

// Finds the partner of each name from the disk in the catalog, -1 if there is
// none. The exact name wins; then the same name with other code points (macOS
// and Windows may spell an umlaut differently), then with other capitals.
static QList<int> match(const QStringList &disk, const QStringList &known)
{
	QList<int>	result(disk.size(), -1);
	QList<bool> taken(known.size(), false);

	for(int round = 0; round < 3; round++) {
		const auto key = [round](const QString &name) {
			if(round == 0) return name;
			const QString normal = name.normalized(QString::NormalizationForm_C);
			return (round == 1) ? normal : normal.toCaseFolded();
		};

		QMultiHash<QString, int> open;
		for(int i = static_cast<int>(known.size()) - 1; i >= 0; i--) {
			if(!taken.at(i)) open.insert(key(known.at(i)), i);
		}
		if(open.isEmpty()) break;
		for(int i = 0; i < disk.size(); i++) {
			if(result.at(i) >= 0) continue;
			const auto it = open.find(key(disk.at(i)));
			if(it == open.end()) continue;
			result[i]	= *it;
			taken[*it] = true;
			open.erase(it);
		}
	}

	return result;
}

// Lists a folder to its end, because Qt does not tell an empty folder from an
// unreadable one, nor whether the drive gave up in the middle
static bool isListable(const QString &folder)
{
#ifdef Q_OS_WIN
	QString pattern = QDir::toNativeSeparators(QDir(folder).absoluteFilePath("*"));
	// longer paths than 260 characters need this prefix
	if(pattern.startsWith("\\\\")) pattern = "\\\\?\\UNC\\" + pattern.mid(2);
	else							   pattern.prepend("\\\\?\\");

	WIN32_FIND_DATAW data;
	const HANDLE	 handle = FindFirstFileW(reinterpret_cast<const wchar_t *>(pattern.utf16()), &data);
	// the root of an empty volume has not even "."
	if(handle == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
	while(FindNextFileW(handle, &data)) {}
	const bool complete = (GetLastError() == ERROR_NO_MORE_FILES);
	FindClose(handle);

	return complete;
#else
	std::error_code						error;
	std::filesystem::directory_iterator it(QFileInfo(folder).filesystemFilePath(), error);
	while(!error && (it != std::filesystem::directory_iterator())) it.increment(error);

	return !error;
#endif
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

ScanJob::~ScanJob()
{
	stop();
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
		mHasRecord = mRecord.load(&db, mMedium);
		if(!mAnyVolume && mHasRecord && (mRecord.match(MediumRecord::fromPath(mPath)) == MediumRecord::Different)) return fail(wrongText());
	}

	mVolume	 = MediumRecord::fromPath(mPath);
	mOptical = mVolume.isOptical();

	Result res = listFolders();
	if(res == Succeeded) res = updateCatalog(db);
	if(res == Succeeded) res = readFiles(db);

	return res;
}

// Step 1: the names of all folders and files
Job::Result ScanJob::listFolders()
{
	QList<DiskFolder> todo = {DiskFolder()};
	const QDir		  root(mPath);

	mState.step = tr("Listing folders");
	report(mState, true);

	while(!todo.isEmpty()) {
		DiskFolder		  folder = todo.takeLast();
		const QString	  full	 = folder.path.isEmpty() ? mPath : root.filePath(folder.path);
		const int		  index	 = static_cast<int>(mDisk.size());
		QList<DiskFolder> children;

		QDirIterator it(full, QDir::Files | QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
		while(it.hasNext()) {
			it.next();
			if(isCancelled()) return Cancelled;

			const QFileInfo info = it.fileInfo();
			const QString	name = it.fileName();
			if(isSystemName(name)) continue;

			if(info.isDir()) {
				// links could lead out of the medium or in circles
				if(info.isSymLink() || info.isJunction()) continue;
				DiskFolder child;
				child.name	 = name;
				child.path	 = joined(folder.path, name);
				child.parent = index;
				children << child;
			} else {
				folder.files.append({name, info.size(), info.lastModified().toSecsSinceEpoch()});
				mState.count++;
				mState.item = joined(folder.path, name);
				report(mState);
			}
		}

		if(!isListable(full)) {
			if(folder.path.isEmpty()) return fail(tr("The folder %1 cannot be read.").arg(QDir::toNativeSeparators(mPath)));
			folder.unreadable = true;
			mSummary.unreadable << folder.path;
		}

		mDisk.append(folder);
		todo << children;
	}

	// a drive that vanished may look like one empty folder after the other
	return isMediumThere() ? Succeeded : fail(lostText());
}

bool ScanJob::isMediumThere() const
{
	if(!QDir(mPath).exists()) return false;

	// a CD may have no serial number, then all the rest must be equal
	const MediumRecord now = MediumRecord::fromPath(mPath);
	const auto		   match = mVolume.match(now);
	return (match == MediumRecord::Same) || ((match == MediumRecord::Unsure) && (mVolume.label == now.label) && (mVolume.size == now.size));
}

QString ScanJob::wrongText() const
{
	return tr("This is not the medium \"%1\".").arg(mName);
}

QString ScanJob::lostText() const
{
	return tr("The medium \"%1\" can no longer be reached. What has been read is kept, \"Refresh medium\" continues from there.").arg(mName);
}

// Step 2: compare with the catalog and enter the differences, all or nothing
Job::Result ScanJob::updateCatalog(DataBase &db)
{
	struct Known {
		DataBase::Id id;
		QString		 name;
		qint64		 size;
		qint64		 modified;
		bool		 seen;
		bool		 recognized;
	};
	struct KnownFolder {
		DataBase::Id id = 0;
		QString		 name;
		int			 parent		= -1;
		bool		 seen		= false;
		bool		 unreadable = false;	// it or a folder above: nobody knows what is in there
		QList<int>	 children;
		QList<Known> files;
	};

	QList<KnownFolder> known;				// parents come before children, like in mDisk
	QList<int>		   folderOf(mDisk.size(), -1);		// partners in "known"
	QList<QList<int>>  filesOf(mDisk.size());

	mState		= JobProgress();
	mState.step = tr("Comparing with the catalog");
	report(mState, true);

	if(!mIsNew) {
		QSqlQuery folders = db.newQuery(), files = db.newQuery();
		folders.prepare("SELECT id, name FROM Folder WHERE parent = ?");
		files.prepare("SELECT id, filename, filesize, mtime, status FROM Entry WHERE folder = ?");

		KnownFolder top;
		top.id = mMedium;
		known << top;
		for(int i = 0; i < known.size(); i++) {
			folders.bindValue(0, known.at(i).id);
			files.bindValue(0, known.at(i).id);
			if(!folders.exec() || !files.exec()) return fail(tr("The catalog cannot be read."));
			while(folders.next()) {
				KnownFolder child;
				child.id	 = folders.value(0).toLongLong();
				child.name	 = folders.value(1).toString();
				child.parent = i;
				known[i].children << static_cast<int>(known.size());
				known << child;
			}
			while(files.next()) {
				known[i].files.append({files.value(0).toLongLong(), files.value(1).toString(), files.value(2).toLongLong(), files.value(3).toLongLong(), false, false});
				const int status = files.value(4).toInt();
				if((status != EntryRecord::ES_OK) && (status != EntryRecord::ES_FAILED)) mSummary.unfinished++;
			}
			if(isCancelled()) return Cancelled;
		}
		folderOf[0] = 0;
	}

	// FAT stores the time in steps of two seconds, and as local time: it moves
	// by whole hours with daylight saving time or on another system
	const auto same = [](const Known &entry, const DiskFile &file) {
		const qint64 shift = qAbs(entry.modified - file.modified), rest = shift % 3600;
		return (entry.size == file.size) && (shift <= 14 * 3600 + 2) && ((rest <= 2) || (rest >= 3598));
	};

	QList<QList<int>> childrenOf(mDisk.size());
	for(int i = 1; i < mDisk.size(); i++) childrenOf[mDisk.at(i).parent] << i;

	for(int i = 0; i < mDisk.size(); i++) {
		const DiskFolder &folder = mDisk.at(i);
		if(folderOf.at(i) < 0) {
			mSummary.added += static_cast<int>(folder.files.size());
			filesOf[i] = QList<int>(folder.files.size(), -1);
			continue;
		}

		KnownFolder &partner = known[folderOf.at(i)];
		partner.seen	   = true;
		partner.unreadable = folder.unreadable;

		QStringList diskNames, knownNames;
		for(int child : std::as_const(childrenOf.at(i))) diskNames << mDisk.at(child).name;
		for(int child : std::as_const(partner.children)) knownNames << known.at(child).name;
		const QList<int> folders = match(diskNames, knownNames);
		for(int k = 0; k < folders.size(); k++) {
			if(folders.at(k) >= 0) folderOf[childrenOf.at(i).at(k)] = partner.children.at(folders.at(k));
		}

		diskNames.clear();
		knownNames.clear();
		for(const DiskFile &file : folder.files) diskNames << file.name;
		for(const Known &entry : std::as_const(partner.files)) knownNames << entry.name;
		filesOf[i] = match(diskNames, knownNames);
		for(int k = 0; k < folder.files.size(); k++) {
			if(filesOf.at(i).at(k) < 0) {
				mSummary.added++;
			} else {
				Known &entry = partner.files[filesOf.at(i).at(k)];
				entry.seen = true;
				const DiskFile &file = folder.files.at(k);
				const bool		equal = same(entry, file);
				if(!equal) mSummary.changed++;
				// CdCat only tells rounded sizes
				entry.recognized = equal || (!mHasRecord && (qAbs(entry.size - file.size) <= qMax<qint64>(1024, file.size / 100)));
			}
		}
	}

	QList<DataBase::Id> missingFiles, missingFolders;
	bool				hidden = false;		// known files in unreadable folders
	for(KnownFolder &folder : known) {
		if((folder.parent >= 0) && known.at(folder.parent).unreadable) folder.unreadable = true;
		if(folder.unreadable) {
			hidden = hidden || !folder.files.isEmpty();
			continue;
		}
		if(!folder.seen) missingFolders << folder.id;
		mSummary.known += static_cast<int>(folder.files.size());
		for(const Known &entry : std::as_const(folder.files)) {
			if(!entry.seen) missingFiles << entry.id;
			if(entry.recognized) mSummary.recognized++;
		}
	}
	mSummary.missing = static_cast<int>(missingFiles.size());

	// Even the number is no proof: copied disks share it. But then it takes a lot
	// to doubt it, files that are only missing are asked for anyway. Without it, or
	// if the folder was chosen by hand, nearly everything has to fit.
	const MediumRecord::Match serials = mHasRecord ? mRecord.matchSerials(mVolume) : MediumRecord::Unsure;
	if(!mIsNew) {
		if(mSummary.known == 0)									 mSummary.doubtful = hidden;
		else if((serials == MediumRecord::Same) && !mAnyVolume) mSummary.doubtful = (mSummary.recognized == 0) || (mSummary.changed > mSummary.recognized);
		if((serials != MediumRecord::Same) || mAnyVolume) {
			mSummary.doubtful = mSummary.doubtful || (mSummary.recognized * 10LL < (static_cast<qint64>(mSummary.known) + mSummary.added) * 9);
		}
	}
	if(mSummary.doubtful && !mConfirm) return fail(wrongText());

	Decision decision = KeepMissing;
	if(!mIsNew && mConfirm) decision = mConfirm(mSummary);
	if((decision == Cancel) || isCancelled()) return Cancelled;

	if(!db.beginTransaction()) return fail(tr("The catalog cannot be written."));

	const auto broken = [&]() {
		db.rollback();
		if(mIsNew) mMedium = 0;		// nothing there to continue with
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
		known << folder;
		folderOf[0] = 0;
	}

	MediumRecord medium = mVolume;
	// what other systems call it, unless this is a new disk
	if((serials == MediumRecord::Same) || (mHasRecord && (serials == MediumRecord::Unsure) && !mSummary.doubtful)) medium.addSerials(mRecord);
	medium.folder  = mMedium;
	medium.scanned = QDateTime::currentSecsSinceEpoch();
	if(!medium.save(&db)) return broken();

	QSqlQuery addFile = db.newQuery(), changeFile = db.newQuery(), dropPreviews = db.newQuery(), dropDetail = db.newQuery(), nameFile = db.newQuery(), nameFolder = db.newQuery();
	addFile.prepare("INSERT INTO Entry (filename, folder, generictype, filesize, mtime, status) VALUES (?, ?, ?, ?, ?, ?)");
	changeFile.prepare("UPDATE Entry SET filesize = ?, mtime = ?, status = ?, generictype = ?, error = NULL, fingerprint = NULL WHERE id = ?");
	// a thumbnail chosen by the user stays, store() makes it anew
	dropPreviews.prepare("DELETE FROM Preview WHERE entry = ? AND NOT (kind = 0 AND timems > 0)");
	dropDetail.prepare("DELETE FROM Detail WHERE entry = ?");
	// files are opened by the name in the catalog, so it must be the one on the disk
	nameFile.prepare("UPDATE Entry SET filename = ? WHERE id = ?");
	nameFolder.prepare("UPDATE Folder SET name = ? WHERE id = ?");

	mState.total = mDisk.size();
	mState.count = 0;
	for(int i = 0; i < mDisk.size(); i++) {		// parents come before children
		const DiskFolder &folder = mDisk.at(i);
		if(folderOf.at(i) < 0) {
			FolderRecord record(&db);
			record.setName(folder.name);
			record.setParent(known.at(folderOf.at(folder.parent)).id);
			record.setType(FolderRecord::FR_FOLDER);
			if(!record.save()) return broken();
			KnownFolder added;
			added.id	= record.getId();
			added.name	= folder.name;
			folderOf[i] = static_cast<int>(known.size());
			known << added;
		}

		const KnownFolder &partner = known.at(folderOf.at(i));
		if((i > 0) && (partner.name != folder.name)) {
			nameFolder.bindValue(0, folder.name);
			nameFolder.bindValue(1, partner.id);
			if(!nameFolder.exec()) return broken();
		}

		for(int k = 0; k < folder.files.size(); k++) {
			const DiskFile		   &file   = folder.files.at(k);
			const int				index  = mIsNew ? -1 : filesOf.at(i).at(k);
			const FileType::Generic type   = FileType::fromFileName(file.name);
			const int				status = (type == FileType::GT_UNKNOWN) ? EntryRecord::ES_OK : EntryRecord::ES_PENDING;

			if(index < 0) {
				addFile.bindValue(0, file.name);
				addFile.bindValue(1, partner.id);
				addFile.bindValue(2, static_cast<int>(type));
				addFile.bindValue(3, file.size);
				addFile.bindValue(4, file.modified);
				addFile.bindValue(5, status);
				if(!addFile.exec()) return broken();
				continue;
			}

			const Known &entry = partner.files.at(index);
			if(entry.name != file.name) {
				nameFile.bindValue(0, file.name);
				nameFile.bindValue(1, entry.id);
				if(!nameFile.exec()) return broken();
			}
			if(!same(entry, file)) {
				changeFile.bindValue(0, file.size);
				changeFile.bindValue(1, file.modified);
				changeFile.bindValue(2, status);
				changeFile.bindValue(3, static_cast<int>(type));
				changeFile.bindValue(4, entry.id);
				dropPreviews.bindValue(0, entry.id);
				dropDetail.bindValue(0, entry.id);
				if(!changeFile.exec() || !dropPreviews.exec() || !dropDetail.exec()) return broken();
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
	// a file without fingerprint could not even be opened, e.g. because another
	// program locked it: that is worth another try, a damaged one only on demand
	query.prepare("WITH RECURSIVE Tree (id, path) AS (SELECT id, '' FROM Folder WHERE id = ? "
				  "UNION ALL SELECT f.id, t.path || f.name || '/' FROM Folder f JOIN Tree t ON f.parent = t.id) "
				  "SELECT e.id, t.path || e.filename, e.generictype, e.status, length(e.fingerprint) FROM Entry e JOIN Tree t ON e.folder = t.id "
				  "WHERE e.status IN (1, 2, 4) OR (e.status = 3 AND (? OR e.fingerprint IS NULL)) ORDER BY t.path, e.filename");
	query.addBindValue(mMedium);
	query.addBindValue(mRetryFailed);
	if(!query.exec()) return false;

	const QDir root(mPath);
	while(query.next()) {
		const Task task{query.value(0).toLongLong(), root.filePath(query.value(1).toString()), static_cast<FileType::Generic>(query.value(2).toInt())};

		switch(query.value(3).toInt()) {
			case EntryRecord::ES_PENDING: tasks << task;	break;
			case EntryRecord::ES_WORKING: suspects << task; break;
			case EntryRecord::ES_FAILED: {
				// see below: an empty fingerprint is what made the program crash
				const bool crashed = !query.isNull(4) && (query.value(4).toInt() == 0);
				(crashed ? suspects : tasks) << task;
				break;
			}
			default: {
				MediaResult result;
				result.error = tr("Thumbarium crashed while reading this file, it is skipped");
				if(!store(db, task, result)) return false;
				QSqlQuery mark = db.newQuery();
				mark.prepare("UPDATE Entry SET fingerprint = x'' WHERE id = ?");
				mark.addBindValue(task.id);
				if(!mark.exec()) return false;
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
	query.addBindValue(result.fingerprint.isEmpty() ? QVariant() : QVariant(db.cipher().hash(result.fingerprint)));
	query.addBindValue(static_cast<int>(result.notMedia ? FileType::GT_UNKNOWN : task.type));
	query.addBindValue(task.id);
	if(!query.exec()) return false;

	QList<MediaPreview> previews = result.previews;
	QList<qint64>		times;
	for(const MediaPreview &preview : result.previews) {
		if(preview.kind == MediaPreview::Frame) times << preview.timeMs;
	}
	query.prepare("SELECT timems FROM Preview WHERE entry = ? AND kind = 0 AND timems > 0");
	query.addBindValue(task.id);
	if(!query.exec()) return false;
	const qint64 chosen = query.next() ? query.value(0).toLongLong() : 0;
	query.finish();
	if((chosen > 0) && !times.isEmpty()) {
		const qint64 best = times.at(ThumbnailRecord::nearest(times, chosen));
		for(const MediaPreview &frame : result.previews) {
			if((frame.kind != MediaPreview::Frame) || (frame.timeMs != best)) continue;
			const MediaPreview thumb = ThumbnailRecord::thumbFrom(frame, chosen, mSettings);
			for(MediaPreview &preview : previews) {
				if((preview.kind == MediaPreview::Thumb) && !thumb.jpeg.isEmpty()) preview = thumb;
			}
			break;
		}
	}

	// unreadable now: the choice waits for the next time
	query.prepare(result.ok ? "DELETE FROM Preview WHERE entry = ?" : "DELETE FROM Preview WHERE entry = ? AND NOT (kind = 0 AND timems > 0)");
	query.addBindValue(task.id);
	if(!query.exec()) return false;

	query.prepare("DELETE FROM Detail WHERE entry = ?");
	query.addBindValue(task.id);
	if(!query.exec()) return false;

	for(const MediaPreview &preview : std::as_const(previews)) {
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
	if(!db.beginTransaction()) return fail(readError);
	if(!setStatus(db, tasks, working)) {
		db.rollback();
		return fail(readError);
	}
	if(!db.commit()) return fail(readError);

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

			// these are in memory as a whole, several at once could be too much
			static QMutex			 largeFile;
			std::unique_lock<QMutex> turn(largeFile, std::defer_lock);
			const FileType::Generic	 type = tasks.at(i).type;
			if(((type == FileType::GT_DOCUMENT) || (type == FileType::GT_IMAGE) || (type == FileType::GT_RAWIMAGE)) && (QFileInfo(tasks.at(i).path).size() > LargeFile)) {
				while(!turn.try_lock_for(std::chrono::milliseconds(100))) if(isCancelled()) return;
			}

			QElapsedTimer timer;
			timer.start();
			std::atomic<bool> timedOut{false};		// RAW files ask from two threads
			const auto stop		= [&] {
				if(timer.elapsed() > FileTimeout) timedOut = true;
				return timedOut || isCancelled();
			};

			MediaResult result = MediaReader::read(tasks.at(i).path, tasks.at(i).type, mSettings, stop);
			// Stays pending: an error is not its fault, and a film may have got
			// only some of its pictures
			if(isCancelled()) return;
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

	// Somebody took the medium away: that says nothing about the files
	// that could not be read, and a film may have got only some of its pictures
	const bool lost = !isCancelled() && !isMediumThere();
	if(lost) {
		for(qsizetype i = 0; i < tasks.size(); i++) {
			if(!finished.at(i)) continue;
			finished[i] = false;
			if(!results.at(i).ok) errors--;
			count--;
		}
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

	if(isCancelled()) return Cancelled;
	return lost ? fail(lostText()) : Succeeded;
}
