// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "scanjob.h"

#include "database.h"
#include "drive.h"
#include "entrydetail.h"
#include "entryrecord.h"
#include "filmrecord.h"
#include "thumbnailrecord.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QReadWriteLock>
#include <QScopeGuard>
#include <QSqlError>
#include <QStorageInfo>
#include <QThreadPool>
#include <QUuid>
#include <QVariant>

#include <algorithm>
#include <chrono>
#include <limits>
#include <mutex>
#include <tuple>

// a single file may not hold up the scan for longer
static const qint64 LargeFile	= 100LL * 1024 * 1024;
static const qint64 MostInMemory = 1024LL * 1024 * 1024;		// larger ones are not read as a whole
static const qint64 FileTimeout = 3 * 60 * 1000;		// for a film: for the next picture
static const qint64 FilmTimeout = 20 * 60 * 1000;		// ... and for all of them

// names are entered in portions of this many, or once a second
static const int NamePortion = 5000;

static const int BusyStep	= 2000;			// ms, for another program that writes; then it looks whether to stop
static const int BusyLimit	= 30000;		// ms, if it is not to wait forever

// Up to version 0.4 comics were archives, without a picture
static bool isOldComic(FileType::Generic type, const QString &name)
{
	return (type == FileType::GT_ARCHIVE) && (FileType::fromFileName(name) == FileType::GT_COMIC);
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

void ScanJob::rename(const QString &name)
{
	QMutexLocker lock(&mNameLock);
	mName = name;
}

QString ScanJob::name() const
{
	QMutexLocker lock(&mNameLock);
	return mName;
}

QString ScanJob::title() const
{
	return mIsNew ? tr("Reading medium") : tr("Refreshing medium");
}

Job::Result ScanJob::work()
{
	DataBase		db;
	const StayAwake awake;

	db.setFile(mCatalog);
	db.setPatience(BusyStep);
	if(!db.init() || !openCatalog(db)) return isCancelled() ? Cancelled : fail(db.errorText());
	mSettings = *db.getSettings();
	// not known because the catalog is busy is something else than not there
	bool found = false;
	if(!loadKnown(db, found)) return catalogError();
	if(!mIsNew && !found) return fail(tr("The medium is not in the catalog."));
	if(mGone) return catalogError();
	mSelection = mOwnSelection ? *mOwnSelection : mSettings.selection();
	if(mSelection.isEmpty()) return fail(tr("No file types are chosen, so there is nothing to read. Please choose them in the settings of the catalog, or for this medium."));

	if(mExpected) {
		mVolume = *mExpected;
		if(!isMediumThere() && !waitForMedium()) return isCancelled() ? Cancelled : fail(tr("The folder %1 cannot be reached.").arg(QDir::toNativeSeparators(mPath)));
	}
	const QString root = QDir(mPath).canonicalPath();
	if(root.isEmpty()) return fail(tr("The folder %1 cannot be reached.").arg(QDir::toNativeSeparators(mPath)));
	mPath = root;

	const QString catalogPath = QFileInfo(mCatalog).canonicalFilePath();
	if(catalogPath.startsWith(mPath.endsWith('/') ? mPath : mPath + '/', Qt::CaseInsensitive)) {
		return fail(tr("The catalog itself lies in this folder. Please move it somewhere else, it would become part of the medium."));
	}

	if(mIsNew) {
		if(found) return fail(tr("A medium with the name %1 already exists.").arg(name()));
	} else {
		mInCatalog = true;

		// never compare with the wrong CD, everything would look missing
		if(!mAnyVolume && mHasRecord && (mRecord.match(mRecord.at(mPath)) == MediumRecord::Different)) return fail(wrongText());
	}

	bool nothingLeft = false;
	if(isPart() || !mPart.files.isEmpty()) {
		if(isPart() && !mHasRecord) return fail(tr("The medium was imported. Please refresh all of it once, then this is possible for its parts as well."));
		if(!loadPart(db)) return catalogError();
		nothingLeft = isPart() && mWhole.isEmpty() && mChosenFiles.isEmpty();		// it may have been removed before the pause
		if(nothingLeft && !mContentOnly) return fail(tr("What was to be refreshed is not in the catalog any more."));
	}

	mVolume	  = MediumRecord::fromPath(mPath, (mHasRecord && !mRecord.markName.isEmpty()) ? mRecord.markName : mSettings.markName());
	lookAtDrive();

	// Without the names of all files there is nothing to continue with, and it
	// must be this medium for certain
	if(!mIsNew && mToken.isEmpty()) {		// made by an older version
		const QString token = QUuid::createUuid().toString(QUuid::WithoutBraces);
		const bool	  known = attempt(db, true, [&] {
			QSqlQuery query = db.newQuery();
			query.prepare("UPDATE Folder SET token = ? WHERE id = ? AND token IS NULL");
			query.addBindValue(token);
			query.addBindValue(mMedium);
			if(!query.exec()) return false;
			query.prepare("SELECT token FROM Folder WHERE id = ?");
			query.addBindValue(mMedium);
			if(!query.exec() || !query.next()) return false;
			mToken = query.value(0).toString();
			return true;
		});
		if(!known) return catalogError();
	}
	const bool contentOnly = nothingLeft || (mContentOnly && mHasRecord && !mAnyVolume && ((mRecord.scanned > 0) || isPart()) && (mRecord.match(mVolume) == MediumRecord::Same));
	if(!contentOnly) {
		Result res = listFolders(db);
		if(res == Succeeded) res = updateCatalog(db);
		if(res != Succeeded) return res;
		mCompared = true;
		emit compared(mSummary.unreadable);
	}

	mListed = true;

	const Result res = readFiles(db);
	if(res == Succeeded) report(mState, true);		// the last one may have been left out
	return res;
}

// What the catalog has of the medium, or for a new one whether its name is taken
bool ScanJob::loadKnown(DataBase &db, bool &found)
{
	return attempt(db, false, [&] {
		QSqlQuery query = db.newQuery();

		found = false;
		if(mIsNew) {
			query.prepare("SELECT 1 FROM Folder WHERE parent IS NULL AND name = ?");
			query.addBindValue(name());
			if(!query.exec()) return false;
			found = query.next();
			return !query.lastError().isValid();
		}

		query.prepare("SELECT name, type, token, types FROM Folder WHERE id = ?");
		query.addBindValue(mMedium);
		if(!query.exec()) return false;
		if(!query.next()) return !query.lastError().isValid();
		if(!mExpectedToken.isEmpty() && (query.value(2).toString() != mExpectedToken)) {		// the name is that of another one, too
			mGone = true;
			found = true;
			return true;
		}
		rename(query.value(0).toString());
		mType		  = static_cast<FolderRecord::Type>(query.value(1).toInt());
		mToken		  = query.value(2).toString();
		mOwnSelection = query.isNull(3) ? std::nullopt : std::optional<TypeSelection>(TypeSelection::fromText(query.value(3).toString()));
		query.finish();

		query.prepare("SELECT 1 FROM Medium WHERE folder = ?");
		query.addBindValue(mMedium);
		if(!query.exec()) return false;
		mHasRecord = query.next();
		if(query.lastError().isValid()) return false;
		query.finish();
		if(mHasRecord && !mRecord.load(&db, mMedium)) return false;
		found = true;
		return true;
	});
}

// Shows what the job is waiting for, but keeps the numbers
void ScanJob::announce(const QString &step)
{
	JobProgress state = mState;

	state.step = step;
	state.item.clear();
	state.searching		 = false;
	state.remaining		 = -1.0;
	state.bytesPerSecond = state.recentBytes = state.recentFiles = 0.0;
	state.type			 = FileType::GT_UNKNOWN;
	report(state, true);
}

void ScanJob::rest(int ms)
{
	for(int i = 0; (i < ms / 100) && !isCancelled(); i++) msleep(100);
}

void ScanJob::showPace(JobProgress &state) const
{
	state.estimates		 = true;
	state.remaining		 = mPace.remaining();
	state.bytes			 = mPace.bytes();
	state.totalBytes	 = mPace.totalBytes();
	state.bytesPerSecond = mPace.bytesPerSecond(mClock.elapsed());
	state.recentBytes	 = mPace.recentBytes();
	state.recentFiles	 = mPace.recentFiles();
	state.parts			 = mPace.parts();
}

Job::Result ScanJob::catalogError()
{
	if(isCancelled()) return Cancelled;

	if(mGone) return fail(tr("The medium \"%1\" is no longer in the catalog, another program has removed it.").arg(name()));
	if(mTaken) return fail(tr("A medium with the name %1 already exists.").arg(name()));
	if(mBusy && isPart()) return fail(tr("Another program is using the catalog and did not let this one write. What has been read is kept, \"Continue\" in the list of jobs goes on from there."));
	if(mBusy) return fail(tr("Another program is using the catalog and did not let this one write. What has been read is kept, \"Refresh medium\" continues from there."));

	const QStorageInfo volume(QFileInfo(mCatalog).absolutePath());
	if(volume.isValid() && (volume.bytesAvailable() >= 0) && (volume.bytesAvailable() < 20 * 1024 * 1024)) return fail(tr("There is no space left where the catalog is. What has been read is kept."));
	if(isPart()) return fail(tr("The catalog cannot be read or written. What has been read is kept, \"Continue\" in the list of jobs goes on from there."));
	return fail(tr("The catalog cannot be read or written. What has been read is kept, \"Refresh medium\" continues from there."));
}

bool ScanJob::attempt(DataBase &db, bool writing, const Step &step)
{
	QElapsedTimer waiting;
	for(int tries = 1;; tries++) {
		QElapsedTimer lost;		// with the time that opening and locking take until they give up
		lost.start();
		if((!writing || (db.beginTransaction() && isStillThere(db))) && step() && (!writing || db.commit())) {
			mBusy = false;
			return true;
		}
		mBusy = (writing && db.isBusy()) || (!db.transactionActive() && db.checkBusy());

		if(db.transactionActive()) db.rollback();
		if(mGone || mTaken) return false;
		if(mBusy && !waiting.isValid()) waiting.start();
		if(mBusy && !isCancelled() && (mPatient || (waiting.elapsed() < BusyLimit))) {		// nothing is broken, only slow
			announce(tr("Waiting until the catalog can be written"));
			rest(1000);
			tries = 0;
			mPace.exclude(lost.elapsed());
			continue;
		}
		// A lost connection has to be made anew, even if the file is there again.
		// If that does not help either, it is something else, e.g. a full disk.
		if(isCancelled() || (tries >= (mPatient ? 5 : 2))) return false;
		if(tries > 1) {
			announce(tr("The catalog cannot be written, trying again"));
			rest(1000);
		}
		if(!reconnect(db)) return false;
		mPace.exclude(lost.elapsed());
	}
}

// Also waits if another program holds it, e.g. to compact it
bool ScanJob::openCatalog(DataBase &db)
{
	QElapsedTimer waiting;

	waiting.start();
	while(!db.open()) {
		if(!db.isBusy() || isCancelled() || (!mPatient && (waiting.elapsed() > BusyLimit))) return false;
		announce(tr("Waiting until the catalog can be written"));
	}
	return true;
}

// Another program may have removed the medium, and its number may already belong to
// another one. False also if the catalog cannot be read.
bool ScanJob::isStillThere(DataBase &db)
{
	if(!mInCatalog || mToken.isEmpty()) return true;

	QSqlQuery query = db.newQuery();
	query.prepare("SELECT token FROM Folder WHERE id = ?");
	query.addBindValue(mMedium);
	if(!query.exec()) return false;
	if(query.next()) mGone = (query.value(0).toString() != mToken);
	else			 mGone = !query.lastError().isValid();
	return !mGone && !query.lastError().isValid();
}

bool ScanJob::reconnect(DataBase &db)
{
	db.close();

	for(int opened = 0; !isCancelled();) {
		if(QFile::exists(mCatalog)) {
			if(openCatalog(db)) {
				// it must still be the same one
				if(isStillThere(db)) return true;
				if(mGone) return false;
				db.close();
			}
			if(++opened >= 10) return false;		// there, but damaged
		}
		if(!mPatient) return false;

		announce(tr("Waiting for the catalog, it cannot be reached"));
		rest(1000);
	}

	return false;
}

bool ScanJob::isSameVolume(const MediumRecord &one, const MediumRecord &now)
{
	// a CD may have no serial number, then all the rest must be equal
	const auto match = one.match(now);
	// the size of a share changes if it is only a part of what the server has
	const qint64 tolerance = one.network ? qMax(one.size, now.size) / 50 : 0;
	return (match == MediumRecord::Same) || ((match == MediumRecord::Unsure) && (one.label == now.label) && (qAbs(one.size - now.size) <= tolerance));
}

static bool isThere(const QString &path, const MediumRecord &volume)
{
	if(!QDir(path).exists()) return false;

	return ScanJob::isSameVolume(volume, volume.at(path));
}

bool ScanJob::isMediumThere() const
{
	return isThere(mPath, mVolume);
}


// Until it is connected again, perhaps with another drive letter
QString ScanJob::findMedium(const QString &path, const MediumRecord &volume, QString &seen)
{
	if(isThere(path, volume)) return path;

	// others with the same number are not the same folder
	const bool real = QDir(path).exists() ? MediumRecord::isReal(path) : !volume.network;
	if(!real && volume.mark.isEmpty()) return QString();

	// searching disturbs the drives that others are reading from
	QStringList				  now;
	const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
	for(const QStorageInfo &one : volumes) now << one.rootPath() + '|' + QString::fromUtf8(one.device()) + '|' + one.name() + '|' + QString::number(one.isReady() ? one.bytesTotal() : -1);
	// a server may show a disk in a folder that was there before
	if(!volume.mark.isEmpty()) now << QString::number(QDateTime::currentSecsSinceEpoch() / 30);
	if(now.join('\n') == seen) return QString();
	seen = now.join('\n');

	const QList<MediumRecord::Place> places = volume.locate(true);
	if((places.size() != 1) || (places.constFirst().match != MediumRecord::Same)) return QString();
	return QDir(places.constFirst().path).canonicalPath();
}

void ScanJob::lookAtDrive()
{
	static QMutex								   mutex;
	static QHash<QString, std::shared_ptr<QMutex>> drives;

	mOptical  = mVolume.isOptical();
	mNetwork  = Drive::isNetwork(mPath);
	mKind	  = Drive::kindOf(mChosen, mType, mOptical, !mOptical && Drive::isSolid(mPath));

	const QString				 disks = Drive::disks(mPath).join('|');
	QMutexLocker				 lock(&mutex);
	std::shared_ptr<QMutex>		&drive = drives[disks];
	if(drive == nullptr) drive = std::make_shared<QMutex>();
	mDrive = drive;
}

bool ScanJob::waitForMedium()
{
	QString seen;

	if(!mPatient || isCancelled()) return false;
	QElapsedTimer away;
	away.start();
	const auto over = qScopeGuard([&] { mPace.exclude(away.elapsed()); });
	emit mediumAway(true, {});
	while(!isCancelled()) {
		announce(tr("Waiting for the medium \"%1\", please connect it again").arg(name()));
		for(int i = 0; (i < 20) && !isCancelled(); i++) msleep(100);
		if(isCancelled()) break;

		const QString path = findMedium(mPath, mVolume, seen);
		if(path.isEmpty()) continue;
		if(path != mPath) mVolume = mVolume.at(path);
		mPath = path;
		lookAtDrive();
		emit mediumPlaced(mPath, mVolume);
		emit mediumAway(false, Drive::disks(mPath));
		return true;
	}

	return false;
}

QString ScanJob::wrongText() const
{
	return tr("This is not the medium \"%1\".").arg(name());
}

QString ScanJob::lostText() const
{
	if(isPart()) return tr("The medium \"%1\" can no longer be reached. What has been read is kept, \"Continue\" in the list of jobs goes on from there.").arg(name());
	return tr("The medium \"%1\" can no longer be reached. What has been read is kept, \"Refresh medium\" continues from there.").arg(name());
}

void ScanJob::forgetListing()
{
	mNodes.clear();
	mUsed.clear();
	mNodesDone = 0;
	mNewFiles.clear();
	mChanged.clear();
	mShifted.clear();
	mHours.clear();
	mUnread.clear();
	mAgain.clear();
	mFileNames.clear();
	mFolderNames.clear();
	mMissingFiles.clear();
	mMissingFolders.clear();
	mUnwanted.clear();
	mHiddenFiles = false;
	mSummary	 = Summary();
	mState.count = 0;
}

// Step 1: the names of all folders and files. Those of a new medium go into the
// catalog at once, on a known one everything is compared first.
Job::Result ScanJob::listFolders(DataBase &db)
{
	const auto stop = [this] { return isCancelled(); };

	mState.step		 = tr("Looking for files");
	mState.searching = true;
	report(mState, true);

	forgetListing();
	mListedFolders.clear();
	Node top;
	top.id	  = mInCatalog ? mMedium : 0;
	top.known = mInCatalog;
	mNodes << top;

	QList<QPair<int, QString>> todo = {{0, QString()}};		// index in mNodes and path
	QElapsedTimer			   entering;
	entering.start();
	while(!todo.isEmpty()) {
		const auto [index, path] = todo.takeLast();
		const QString full		 = path.isEmpty() ? mPath : FolderListing::filePath(mPath, path);

		FolderListing listing = FolderListing::read(full, stop);
		const bool	  doubt	  = !listing.complete || listing.vanished;
		if(listing.vanished && !isCancelled()) msleep(200);
		if(doubt && !isCancelled()) listing = FolderListing::read(full, stop);
		if(!listing.complete && !isCancelled() && isMediumThere()) {		// perhaps it is back by now
			msleep(200);
			listing = FolderListing::read(full, stop);
		}
		// where it was there may be an empty folder now
		if(doubt && listing.complete && !isMediumThere()) listing.complete = false;
		if(!listing.complete && !isCancelled() && !isMediumThere()) {
			if(waitForMedium()) {
				todo << qMakePair(index, path);
				continue;
			}
			if(!isCancelled()) {
				if(mIsNew) enterNew(db);
				return fail(lostText());
			}
		}
		if(isCancelled()) {
			if(mIsNew && !mNewFiles.isEmpty()) enterNew(db);
			return Cancelled;
		}
		if(listing.complete && isPart()) mListedFolders << path;
		if(!listing.complete) {
			if(path.isEmpty()) return fail(tr("The folder %1 cannot be read.").arg(QDir::toNativeSeparators(mPath)));
			mSummary.unreadable << path;
		}

		// our own files are none of the medium, but others may have the same name
		const auto isMark = [&](const QString &name) { return ((name == mSettings.markName()) || (name == mVolume.markName)) && !MediumRecord::readMark(full, name).isEmpty(); };
		listing.files.removeIf([&](const FolderListing::File &file) { return !mSelection.contains(file.name) || isMark(file.name); });
		mState.count += listing.files.size();
		mState.item	  = path;
		report(mState);

		QList<QPair<int, QString>> children;
		if(mNodes.at(index).id != 0 && !mIsNew) {
			if(!compareFolder(db, index, listing, path, children)) return catalogError();
		} else {
			for(const QString &name : std::as_const(listing.folders)) {
				Node node;
				node.parent = index;
				node.name	= name;
				children << qMakePair(static_cast<int>(mNodes.size()), joined(path, name));
				mNodes << node;
			}
			for(const FolderListing::File &file : std::as_const(listing.files)) addNewFile(index, file);
		}
		// the last one comes first, so the folders follow each other as on the disk
		std::reverse(children.begin(), children.end());
		todo << children;

		if(mIsNew && ((mNewFiles.size() >= NamePortion) || (entering.elapsed() > 1000))) {
			const Result res = enterNew(db);
			if(res != Succeeded) return res;
			entering.restart();
		}
	}

	// A drive that vanished may look like one empty folder after the other: files
	// would seem missing, or a new medium complete.
	if(!isMediumThere()) {
		if(mIsNew && !mNewFiles.isEmpty()) {
			const Result res = enterNew(db);
			if(res != Succeeded) return res;
		}
		if(!waitForMedium()) return isCancelled() ? Cancelled : fail(lostText());
		return listFolders(db);
	}

	return Succeeded;
}

// Which folders lead to what is wanted. What is not in the catalog any more is left out.
// Names do not count: they may have been corrected, here or by the user.
bool ScanJob::loadPart(DataBase &db)
{
	return attempt(db, false, [&] {
		QHash<DataBase::Id, QString> paths;
		QSqlQuery					 query = db.newQuery();

		mWanted.clear();
		mPartRefs.clear();
		mChosenFiles.clear();
		mWhole.clear();
		mPartFolders.clear();
		query.setForwardOnly(true);
		query.prepare("WITH RECURSIVE Tree (id, parent, name, path) AS (SELECT id, 0, name, '' FROM Folder WHERE id = ? "
					  "UNION ALL SELECT f.id, f.parent, f.name, t.path || f.name || '/' FROM Folder f JOIN Tree t ON f.parent = t.id) SELECT id, parent, name, path FROM Tree");
		query.addBindValue(mMedium);
		if(!query.exec()) return false;
		while(query.next()) {
			const DataBase::Id id = query.value(0).toLongLong();
			mPartRefs.insert(id, EntryRef{id, query.value(1).toLongLong(), query.value(2).toString()});
			paths.insert(id, query.value(3).toString());
		}
		if(query.lastError().isValid()) return false;
		query.finish();

		const auto lead = [this](DataBase::Id folder) {		// from the medium to this one
			for(DataBase::Id child = folder; child != mMedium;) {
				const DataBase::Id parent = mPartRefs.value(child).folder;
				mWanted[parent].folders << child;
				child = parent;
			}
		};
		const auto inside = [this](DataBase::Id folder) {
			for(DataBase::Id id = folder; id != 0; id = mPartRefs.value(id).folder) if(mWhole.contains(id)) return true;
			return false;
		};
		QList<DataBase::Id> folders;
		for(const EntryRef &folder : std::as_const(mPart.folders)) {
			const auto known = mPartRefs.constFind(folder.id);
			if((known != mPartRefs.cend()) && (folder.id != mMedium) && (known->folder == folder.folder)) folders << folder.id;
		}
		mWhole = QSet<DataBase::Id>(folders.cbegin(), folders.cend());
		for(DataBase::Id folder : std::as_const(folders)) {
			if(inside(mPartRefs.value(folder).folder)) continue;		// one above is wanted as well
			lead(folder);
			mPartFolders << paths.value(folder).chopped(1);
		}
		if(isPart()) mWanted[mMedium];		// even if nothing is left: never compared as a whole
		query.prepare("SELECT filename FROM Entry WHERE id = ? AND folder = ?");
		for(const EntryRef &file : std::as_const(mPart.files)) {
			if(!mPartRefs.contains(file.folder)) continue;
			query.bindValue(0, file.id);
			query.bindValue(1, file.folder);
			if(!query.exec()) return false;
			const bool there = query.next();
			if(!there && query.lastError().isValid()) return false;
			if(!there) continue;
			mChosenFiles.insert(file.id, EntryRef{file.id, file.folder, query.value(0).toString()});
			if(!isPart() || inside(file.folder)) continue;
			mWanted[file.folder].files << file.id;
			lead(file.folder);
		}
		return true;
	});
}

// A folder that is not on the medium any more. If only a part of it is wanted, only that
// is missing: nobody asked for the rest.
bool ScanJob::addMissing(DataBase &db, const Missing &folder, bool hidden)
{
	const auto wanted = mWanted.constFind(folder.id);
	int		   files  = 0;

	if(wanted != mWanted.cend()) {
		for(DataBase::Id id : wanted->folders) if(!addMissing(db, Missing{id, folder.id, mPartRefs.value(id).name}, hidden)) return false;
		for(DataBase::Id id : wanted->files) if(!hidden) mMissingFiles << Missing{id, folder.id, mChosenFiles.value(id).name};
		files = static_cast<int>(wanted->files.size());
	} else {
		if(!countBelow(db, folder.id, files)) return false;
		if(!hidden) mMissingFolders << folder;
	}
	if(hidden) {
		mHiddenFiles = mHiddenFiles || (files > 0);
	} else {
		mSummary.missing += files;
		mSummary.known	 += files;
	}
	return true;
}

// Its folders go into the catalog with it
void ScanJob::addNewFile(int node, const FolderListing::File &file)
{
	QList<int> above;

	for(int i = node; (i >= 0) && !mNodes.at(i).used && !mNodes.at(i).known; i = mNodes.at(i).parent) above.prepend(i);
	for(int i : std::as_const(above)) mNodes[i].used = true;
	mUsed << above;
	mNewFiles << NewFile{node, file};
	mSummary.added++;
}

bool ScanJob::countBelow(DataBase &db, DataBase::Id folder, int &files)
{
	return attempt(db, false, [&] {
		QSqlQuery query = db.newQuery();
		query.prepare("WITH RECURSIVE Tree (id) AS (SELECT ? UNION ALL SELECT f.id FROM Folder f JOIN Tree t ON f.parent = t.id) SELECT count(*) FROM Entry WHERE folder IN (SELECT id FROM Tree)");
		query.addBindValue(folder);
		if(!query.exec() || !query.next()) return false;
		files = query.value(0).toInt();
		return true;
	});
}

// Notes the differences between a folder on the disk and in the catalog
bool ScanJob::compareFolder(DataBase &db, int index, const FolderListing &listing, const QString &path, QList<QPair<int, QString>> &todo)
{
	struct Known {
		DataBase::Id	  id;
		QString			  name;
		qint64			  size;
		qint64			  modified;
		int				  status;
		FileType::Generic type;
		bool			  unread;		// nobody ever looked into it
		bool			  passed;		// it was not wanted when it should have been read
		bool			  detail;
	};
	QList<QPair<DataBase::Id, QString>> knownFolders;
	QList<Known>						knownFiles;
	const DataBase::Id					id	   = mNodes.at(index).id;
	const bool							hidden = mNodes.at(index).hidden || !listing.complete;
	// the names are compared with all of them, or another one might be taken for the one that is wanted
	const auto							part   = mWanted.constFind(id);
	const bool							partly = (part != mWanted.cend());

	const bool ok = attempt(db, false, [&] {
		knownFolders.clear();
		knownFiles.clear();
		QSqlQuery query = db.newQuery();
		query.setForwardOnly(true);
		query.prepare("SELECT id, name FROM Folder WHERE parent = ?");
		query.addBindValue(id);
		if(!query.exec()) return false;
		while(query.next()) knownFolders.append({query.value(0).toLongLong(), query.value(1).toString()});
		if(query.lastError().isValid()) return false;
		query.prepare("SELECT id, filename, filesize, mtime, status, generictype, fingerprint IS NULL, status = 0 AND length(fingerprint) = 0, EXISTS (SELECT 1 FROM Detail d WHERE d.entry = Entry.id) FROM Entry WHERE folder = ?");
		query.addBindValue(id);
		if(!query.exec()) return false;
		while(query.next()) {
			knownFiles.append({query.value(0).toLongLong(), query.value(1).toString(), query.value(2).toLongLong(), query.value(3).toLongLong(),
							   query.value(4).toInt(), static_cast<FileType::Generic>(query.value(5).toInt()), query.value(6).toBool(), query.value(7).toBool(), query.value(8).toBool()});
		}
		return !query.lastError().isValid();		// half a list would look like new files
	});
	if(!ok) return false;

	QStringList names;
	for(const auto &folder : std::as_const(knownFolders)) names << folder.second;
	const QList<int> folders = match(listing.folders, names);
	QList<bool>		 seen(knownFolders.size(), false);
	for(int i = 0; i < folders.size(); i++) {
		if(partly && ((folders.at(i) < 0) || !part->folders.contains(knownFolders.at(folders.at(i)).first))) continue;
		Node node;
		node.parent = index;
		node.name	= listing.folders.at(i);
		node.hidden = hidden;
		if(folders.at(i) >= 0) {
			const auto &folder = knownFolders.at(folders.at(i));
			seen[folders.at(i)] = true;
			node.id				= folder.first;
			node.known			= true;
			if(folder.second != node.name) mFolderNames << NewName{folder.first, node.name, folder.second};
		}
		todo << qMakePair(static_cast<int>(mNodes.size()), joined(path, node.name));
		mNodes << node;
	}
	for(int i = 0; i < knownFolders.size(); i++) {
		if(seen.at(i) || (partly && !part->folders.contains(knownFolders.at(i).first))) continue;
		if(!addMissing(db, Missing{knownFolders.at(i).first, id, knownFolders.at(i).second}, hidden)) return false;
	}

	// whether they are still there makes no difference
	knownFiles.removeIf([&](const Known &entry) {
		if(mSelection.contains(entry.name)) return false;
		if(partly && !part->files.contains(entry.id)) return true;
		mUnwanted << Missing{entry.id, id, entry.name};
		mSummary.unwanted++;
		return true;
	});

	names.clear();
	for(const Known &entry : std::as_const(knownFiles)) names << entry.name;
	QStringList diskNames;
	for(const FolderListing::File &file : listing.files) diskNames << file.name;
	const QList<int> files = match(diskNames, names);
	seen = QList<bool>(knownFiles.size(), false);
	for(int i = 0; i < files.size(); i++) {
		const FolderListing::File &file = listing.files.at(i);
		if(partly && ((files.at(i) < 0) || !part->files.contains(knownFiles.at(files.at(i)).id))) continue;
		if(files.at(i) < 0) {
			addNewFile(index, file);
			continue;
		}

		const Known &entry = knownFiles.at(files.at(i));
		seen[files.at(i)]  = true;
		if(entry.name != file.name) mFileNames << NewName{entry.id, file.name, entry.name};

		const bool equal = FolderListing::isSame(entry.size, entry.modified, file);
		if(equal) {
			const int hours = qRound((file.modified - entry.modified) / 3600.0);
			mHours[hours]++;
			// With a fingerprint the content decides before an original is changed, that must stay so
			if((hours != 0) && (entry.unread || entry.passed)) mShifted << Shifted{entry.id, entry.modified, file.modified};
		}
		if(!equal) {
			mSummary.changed++;
			mChanged << ChangedFile{entry.id, entry.status, file};
		} else if((entry.status == EntryRecord::ES_OK) || ((entry.status == EntryRecord::ES_FAILED) && isOldComic(entry.type, file.name))) {
			// With a fingerprint its content is known to be nothing that can be shown
			const bool never = (entry.type == FileType::GT_UNKNOWN) && entry.unread && mSelection.reads(file.name) && (file.size > 0);
			const bool comic = isOldComic(entry.type, file.name) && mSelection.reads(file.name);
			if(entry.passed || never || comic) {
				mUnread << Unread{entry.id, ((entry.type == FileType::GT_UNKNOWN) || comic) ? FileType::fromFileName(file.name) : entry.type, entry.detail ? EntryRecord::ES_OUTDATED : EntryRecord::ES_PENDING};
				mSummary.unfinished++;
			} else if((entry.status == EntryRecord::ES_OK) && !mContentOnly && mChosenFiles.contains(entry.id) && mSelection.reads(file.name)) {		// not once more after a pause
				mSummary.again++;
				mAgain << Missing{entry.id, id, file.name};
			}
		}
		// CdCat only tells rounded sizes
		if(!hidden && (equal || (!mHasRecord && (qAbs(entry.size - file.size) <= qMax<qint64>(1024, file.size / 100))))) mSummary.recognized++;
	}
	int compared = 0;
	for(int i = 0; i < knownFiles.size(); i++) {
		if(partly && !part->files.contains(knownFiles.at(i).id)) continue;
		compared++;
		const int status = knownFiles.at(i).status;
		if((status != EntryRecord::ES_OK) && (status != EntryRecord::ES_FAILED)) mSummary.unfinished++;
		if(hidden || seen.at(i)) continue;
		mMissingFiles << Missing{knownFiles.at(i).id, id, knownFiles.at(i).name};
		mSummary.missing++;
	}
	if(hidden) mHiddenFiles = mHiddenFiles || (compared > 0);
	else	   mSummary.known += compared;

	return true;
}

// Step 2: enter the differences. What is gone goes first, then the names.
// Nothing has to be undone if this stops halfway, the next refresh goes on.
Job::Result ScanJob::updateCatalog(DataBase &db)
{
	mState.searching = false;

	// Even the number is no proof: copied disks share it. But then it takes a lot
	// to doubt it, files that are only missing are asked for anyway. Without it, or
	// if the folder was chosen by hand, nearly everything has to fit.
	const MediumRecord::Match serials = mHasRecord ? mRecord.matchSerials(mVolume) : MediumRecord::Unsure;
	if(!mIsNew) {
		// if the names were not read to the end, many new ones are no surprise
		const qint64 added = (mHasRecord && (mRecord.scanned == 0)) ? 0 : mSummary.added;
		if(mSummary.known == 0)									 mSummary.doubtful = mHiddenFiles;
		else if((serials == MediumRecord::Same) && !mAnyVolume) mSummary.doubtful = (mSummary.recognized == 0) || (mSummary.changed > mSummary.recognized);
		if((serials != MediumRecord::Same) || mAnyVolume) {
			mSummary.doubtful = mSummary.doubtful || (mSummary.recognized * 10LL < (mSummary.known + added) * 9);
		}
		// a few files prove nothing: that they have all changed may be why they are refreshed
		if(isPart()) {
			const bool sure = !mAnyVolume && ((serials == MediumRecord::Same) || (!mRecord.mark.isEmpty() && (mRecord.mark == mVolume.mark)));
			mSummary.doubtful = !sure && ((mSummary.known == 0) || (mSummary.recognized * 10LL < (mSummary.known + added) * 9));
		}
		if(mSummary.doubtful && !mConfirm) return fail(wrongText());

		// Which medium this is comes first. Never decided without asking: it may as well be
		// a copy that was made without the file.
		mLostMark = LeaveIt;
		if(isPart()) {		// that is for a refresh of the whole medium
		} else if(mHasRecord && !mRecord.mark.isEmpty() && mVolume.mark.isEmpty() && wantsMark() && !QFileInfo::exists(QDir(mPath).filePath(markName()))) {
			if(mAskLostMark) mLostMark = mAskLostMark(false);
			if((mLostMark == StopRefresh) || isCancelled()) return Cancelled;
		} else if(mHasRecord && !mRecord.mark.isEmpty() && !mVolume.mark.isEmpty() && (mRecord.mark != mVolume.mark)) {		// its folder was chosen by hand
			if((mAskLostMark && (mAskLostMark(true) == StopRefresh)) || isCancelled()) return Cancelled;
		}

		const Decision decision = mConfirm ? mConfirm(mSummary) : KeepMissing;
		if((decision == Cancel) || isCancelled()) return Cancelled;

		Result res = Succeeded;
		if(decision & RemoveMissing) res = remove(db, tr("Removing missing files"), mMissingFiles, mMissingFolders);
		if((res == Succeeded) && !mUnwanted.isEmpty()) res = (decision & RemoveUnwanted) ? remove(db, tr("Removing files that are no longer wanted"), mUnwanted, {}) : passOver(db);
		if(res == Succeeded) res = enterChanges(db);
		if(res != Succeeded) return res;
	}

	Result res = enterNew(db);
	if(res == Succeeded) res = removeEmptyFolders(db);
	if(res != Succeeded) return res;

	// what other systems call it, unless this is a new disk
	return finishListing(db, (serials == MediumRecord::Same) || (mHasRecord && (serials == MediumRecord::Unsure) && !mSummary.doubtful));
}

QString ScanJob::markName() const
{
	return !mVolume.markName.isEmpty() ? mVolume.markName : !mRecord.markName.isEmpty() ? mRecord.markName : mSettings.markName();
}

bool ScanJob::wantsMark() const
{
	if(mOptical || (mSettings.marks() == CatalogSettings::NoMarks)) return false;
	return (mSettings.marks() == CatalogSettings::AllMarks) || mNetwork || mVolume.serials[MediumRecord::thisSystem()].isEmpty() || !mRecord.mark.isEmpty();
}

// The number of the medium is that in its file. If there is none it gets one, as far as
// the user wants that and the medium can be written.
bool ScanJob::setMark(DataBase &db, MediumRecord &medium)
{
	const QString name	 = markName();
	const int	  system = MediumRecord::thisSystem();
	const QString serial = mVolume.serials[system];
	QString		  number = mVolume.mark;
	bool		  copy	 = false;

	// Another medium has the same: all its files were copied to this one, or this is the
	// same folder in another way. Only if both are there it is certain. If not, both keep
	// the number, and OriginalJob touches neither.
	if(!number.isEmpty() && (mSettings.marks() != CatalogSettings::NoMarks)) {
		QList<MediumRecord> others;
		const bool ok = attempt(db, false, [&] {
			QSqlQuery query = db.newQuery();
			others.clear();
			query.prepare("SELECT folder FROM Medium WHERE mark = ? AND folder <> ?");
			query.addBindValue(number);
			query.addBindValue(mMedium);
			if(!query.exec()) return false;
			while(query.next()) {
				MediumRecord other;
				if(other.load(&db, query.value(0).toLongLong())) others << other;
			}
			return true;
		});
		if(!ok) return false;
		for(const MediumRecord &other : std::as_const(others)) {
			if(!serial.isEmpty() && !other.serials[system].isEmpty() && (serial != other.serials[system])) copy = true;
			const QList<MediumRecord::Place> places = copy ? QList<MediumRecord::Place>() : other.locate();
			for(const MediumRecord::Place &place : places) {
				if((place.match == MediumRecord::Same) && !MediumRecord::isSameFolder(mPath, place.path).value_or(true)) copy = true;
			}
		}
		if(copy && MediumRecord::removeMark(mPath, name)) number.clear();
	}

	const bool lost = !copy && number.isEmpty() && !mRecord.mark.isEmpty();
	if(number.isEmpty() && wantsMark() && (!lost || (mLostMark != LeaveIt))) {
		number = (lost && (mLostMark == SameMedium)) ? mRecord.mark : MediumRecord::newMark();
		if(!MediumRecord::writeMark(mPath, name, number)) number.clear();
	}
	mVolume.setMark(name, number);
	// what is known stays known, nothing else is this medium for certain then
	if(number.isEmpty() && !copy) number = mRecord.mark;
	medium.setMark(name, number);
	return true;
}

Job::Result ScanJob::finishListing(DataBase &db, bool certain)
{
	const auto finish = [this] {
		emit mediumPlaced(mPath, mVolume);		// it may have got a number, or another one
		const Summary summary = mSummary;
		forgetListing();
		mSummary = summary;
		emit entered();
		return Succeeded;
	};
	if(isPart()) return finish();		// nobody knows more of the medium than before

	// A disk and its copy at the same time would each take the other for the original,
	// and both would lose the number
	static QMutex					   marks;
	std::unique_lock<QMutex>		   turn(marks, std::defer_lock);
	while(!turn.try_lock_for(std::chrono::milliseconds(100))) if(isCancelled()) return Cancelled;

	MediumRecord medium = mVolume;
	if(!setMark(db, medium)) return catalogError();
	if(certain) medium.addSerials(mRecord);
	medium.folder  = mMedium;
	medium.scanned = QDateTime::currentSecsSinceEpoch();		// only now the names are complete
	if(!attempt(db, true, [&] { return medium.save(&db); })) return catalogError();
	turn.unlock();
	return finish();
}

// They stay as they are and are not read any more, until their type is chosen again:
// an empty fingerprint tells that then something is left to do
Job::Result ScanJob::passOver(DataBase &db)
{
	for(qsizetype i = 0; i < mUnwanted.size(); i += NamePortion) {
		if(isCancelled()) return Cancelled;
		const QList<Missing> part = mUnwanted.mid(i, NamePortion);
		const bool done = attempt(db, true, [&] {
			QSqlQuery query = db.newQuery();
			query.prepare("UPDATE Entry SET status = 0, fingerprint = x'' WHERE id = ? AND folder = ? AND filename = ? AND status IN (1, 2, 4, 5, 6)");
			for(const Missing &file : part) {
				query.bindValue(0, file.id);
				query.bindValue(1, file.folder);
				query.bindValue(2, file.name);
				if(!query.exec()) return false;
			}
			return true;
		});
		if(!done) return catalogError();
	}
	return Succeeded;
}

// Left over when the last file of a folder was removed
Job::Result ScanJob::removeEmptyFolders(DataBase &db)
{
	for(int removed = 1; removed > 0;) {
		if(isCancelled()) return Cancelled;
		if(!attempt(db, true, [&] { return FolderRecord::removeEmpty(&db, mMedium, NamePortion, removed); })) return catalogError();
		if(removed > 0) emit entered();
	}
	return Succeeded;
}

Job::Result ScanJob::remove(DataBase &db, const QString &step, const QList<Missing> &files, const QList<Missing> &missingFolders)
{
	mState		 = JobProgress();
	mState.step	 = step;
	mState.total = missingFolders.isEmpty() ? files.size() : mSummary.missing;
	report(mState, true);

	// with everything below, which is no longer on the disk either
	QList<DataBase::Id> folders;
	const bool ok = attempt(db, false, [&] {
		folders.clear();
		QSqlQuery query = db.newQuery();
		query.prepare("WITH RECURSIVE Tree (id) AS (SELECT id FROM Folder WHERE id = ? AND parent = ? AND name = ? UNION ALL SELECT f.id FROM Folder f JOIN Tree t ON f.parent = t.id) SELECT id FROM Tree");
		for(const Missing &folder : missingFolders) {
			query.bindValue(0, folder.id);
			query.bindValue(1, folder.folder);
			query.bindValue(2, folder.name);
			if(!query.exec()) return false;
			while(query.next()) folders << query.value(0).toLongLong();
			if(query.lastError().isValid()) return false;
		}
		return true;
	});
	if(!ok) return catalogError();

	const int portion = 500;
	for(qsizetype i = 0; i < files.size(); i += portion) {
		if(isCancelled()) return Cancelled;
		const QList<Missing> part = files.mid(i, portion);
		const bool done = attempt(db, true, [&] {
			QSqlQuery query = db.newQuery();
			query.prepare("DELETE FROM Entry WHERE id = ? AND folder = ? AND filename = ?");
			for(const Missing &file : part) {
				query.bindValue(0, file.id);
				query.bindValue(1, file.folder);
				query.bindValue(2, file.name);
				if(!releaseCover(db, file.id) || !query.exec()) return false;
			}
			return true;
		});
		if(!done) return catalogError();
		mState.count += part.size();
		report(mState);
	}

	for(qsizetype i = 0; i < folders.size();) {
		if(isCancelled()) return Cancelled;
		qsizetype next = i;
		int		  removed = 0;
		const bool done = attempt(db, true, [&] {
			QSqlQuery query = db.newQuery();
			query.prepare("DELETE FROM Entry WHERE id IN (SELECT id FROM Entry WHERE folder = ? LIMIT ?)");
			next	= i;
			removed = 0;
			while((next < folders.size()) && (removed < portion)) {
				const int most = portion - removed;
				query.bindValue(0, folders.at(next));
				query.bindValue(1, most);
				if(!query.exec()) return false;
				removed += query.numRowsAffected();
				if(query.numRowsAffected() < most) next++;
			}
			return true;
		});
		if(!done) return catalogError();
		i = next;
		mState.count += removed;
		report(mState);
	}
	const bool done = attempt(db, true, [&] {
		QSqlQuery query = db.newQuery();
		query.prepare("DELETE FROM Folder WHERE id = ? AND parent = ? AND name = ?");
		for(const Missing &folder : missingFolders) {
			query.bindValue(0, folder.id);
			query.bindValue(1, folder.folder);
			query.bindValue(2, folder.name);
			if(!query.exec()) return false;
		}
		return true;
	});
	if(!done) return catalogError();
	emit entered();

	return Succeeded;
}

Job::Result ScanJob::enterChanges(DataBase &db)
{
	mState		 = JobProgress();
	mState.step	 = tr("Entering changes");
	mState.total = mFolderNames.size() + mFileNames.size() + mChanged.size() + mUnread.size() + mAgain.size() + mShifted.size();
	report(mState, true);

	const auto portions = [&](qsizetype count, const QString &sql, const std::function<bool(QSqlQuery &, qsizetype)> &change) {
		for(qsizetype i = 0; i < count; i += NamePortion) {
			if(isCancelled()) return false;
			const qsizetype end = qMin(count, i + NamePortion);
			const bool done = attempt(db, true, [&] {
				QSqlQuery query = db.newQuery();
				if(!query.prepare(sql)) return false;
				for(qsizetype k = i; k < end; k++) if(!change(query, k)) return false;
				return true;
			});
			if(!done) return false;
			mState.count += end - i;
			report(mState);
		}
		return true;
	};

	// files are opened by the name in the catalog, so it must be the one on the disk
	bool ok = true;
	for(const auto &[table, column, names] : {std::make_tuple("Folder", "name", &mFolderNames), std::make_tuple("Entry", "filename", &mFileNames)}) {
		const QList<NewName> &list = *names;
		ok = ok && portions(list.size(), QString("UPDATE %1 SET %2 = ? WHERE id = ? AND %2 = ?").arg(table, column), [&list](QSqlQuery &query, qsizetype i) {
			query.bindValue(0, list.at(i).name);
			query.bindValue(1, list.at(i).id);
			query.bindValue(2, list.at(i).before);
			return query.exec();
		});
	}

	// Its old previews can be seen until it is read again
	QList<DataBase::Id> plain;
	ok = ok && portions(mChanged.size(), "UPDATE Entry SET filesize = ?, mtime = ?, status = ?, generictype = ?, error = NULL, fingerprint = NULL WHERE id = ? AND filename = ?", [&](QSqlQuery &query, qsizetype i) {
		const ChangedFile		&changed = mChanged.at(i);
		const FileType::Generic type	 = FileType::fromFileName(changed.file.name);
		const bool				 wasRead = (changed.status == EntryRecord::ES_OK) || (changed.status == EntryRecord::ES_OUTDATED);
		if(!mSelection.reads(changed.file.name)) plain << changed.id;
		query.bindValue(0, changed.file.size);
		query.bindValue(1, changed.file.modified);
		query.bindValue(2, !mSelection.reads(changed.file.name) ? EntryRecord::ES_OK : wasRead ? EntryRecord::ES_OUTDATED : EntryRecord::ES_PENDING);
		query.bindValue(3, static_cast<int>(type));
		query.bindValue(4, changed.id);
		query.bindValue(5, changed.file.name);
		return query.exec();
	});
	for(const char *table : {"Preview", "Detail"}) {
		ok = ok && portions(plain.size(), QString("DELETE FROM %1 WHERE entry = ?").arg(table), [&plain](QSqlQuery &query, qsizetype i) {
			query.bindValue(0, plain.at(i));
			return query.exec();
		});
	}
	ok = ok && portions(mUnread.size(), "UPDATE Entry SET status = ?, generictype = ?, fingerprint = NULL WHERE id = ?", [&](QSqlQuery &query, qsizetype i) {
		query.bindValue(0, mUnread.at(i).status);
		query.bindValue(1, static_cast<int>(mUnread.at(i).type));
		query.bindValue(2, mUnread.at(i).id);
		return query.exec();
	});

	// with its fingerprint: if it cannot be read now, what was there stays
	ok = ok && portions(mAgain.size(), "UPDATE Entry SET status = 5 WHERE id = ? AND folder = ? AND filename = ? AND status = 0", [&](QSqlQuery &query, qsizetype i) {
		query.bindValue(0, mAgain.at(i).id);
		query.bindValue(1, mAgain.at(i).folder);
		query.bindValue(2, mAgain.at(i).name);
		return query.exec();
	});

	// By whole hours, see isSame(). An original is only changed if its time is the one in
	// the catalog. A clock moves nearly all files alike, otherwise it may be another file.
	int equal = 0;
	for(const int files : std::as_const(mHours)) equal += files;
	mShifted.removeIf([&](const Shifted &file) {
		const int files = mHours.value(qRound((file.now - file.before) / 3600.0));
		return (files < 2) || (files < equal * 0.9);
	});
	ok = ok && portions(mShifted.size(), "UPDATE Entry SET mtime = ? WHERE id = ? AND mtime = ?", [&](QSqlQuery &query, qsizetype i) {
		query.bindValue(0, mShifted.at(i).now);
		query.bindValue(1, mShifted.at(i).id);
		query.bindValue(2, mShifted.at(i).before);
		return query.exec();
	});

	return ok ? Succeeded : catalogError();
}

// The folders and files that are not in the catalog yet
Job::Result ScanJob::enterNew(DataBase &db)
{
	if(mToken.isEmpty()) mToken = QUuid::createUuid().toString(QUuid::WithoutBraces);

	qsizetype file	= 0;
	bool	  again = false;		// the last attempt may have got through after all

	while(!mInCatalog || (mNodesDone < mUsed.size()) || (file < mNewFiles.size())) {
		if((file > 0) && isCancelled()) return Cancelled;
		const qsizetype nodes = qMin(mUsed.size(), mNodesDone + NamePortion);
		const qsizetype files = (nodes < mUsed.size()) ? file : qMin(mNewFiles.size(), file + NamePortion);

		again = false;
		const bool done = attempt(db, true, [&] {
			QSqlQuery query = db.newQuery();

			if(!mInCatalog) {
				DataBase::Id id = 0;
				if(again) {
					query.prepare("SELECT id FROM Folder WHERE parent IS NULL AND token = ?");
					query.addBindValue(mToken);
					if(!query.exec()) return false;
					if(query.next()) id = query.value(0).toLongLong();
					query.finish();
				}
				again = true;
				if(id == 0) {
					query.prepare("SELECT 1 FROM Folder WHERE parent IS NULL AND name = ?");
					query.addBindValue(name());
					if(!query.exec()) return false;
					mTaken = query.next();
					query.finish();
					if(mTaken) return false;
					FolderRecord root(&db);
					root.setName(name());
					root.setParent(FolderRecord::TopLevel);
					root.setType(mType);
					if(!root.save()) return false;
					id = root.getId();
					query.prepare("UPDATE Folder SET token = ? WHERE id = ?");
					query.addBindValue(mToken);
					query.addBindValue(id);
					if(!query.exec() || !CatalogSettings::setOwnSelection(&db, id, mOwnSelection)) return false;
				}
				MediumRecord medium = mVolume;
				medium.folder  = id;
				medium.scanned = 0;		// not complete yet
				if(!medium.save(&db)) return false;
				mNodes[0].id	= id;
				mNodes[0].known = true;
			}

			QSqlQuery find = db.newQuery();
			query.prepare("INSERT OR IGNORE INTO Folder (name, parent, type) VALUES (?, ?, ?)");
			find.prepare("SELECT id FROM Folder WHERE parent = ? AND name = ?");
			for(qsizetype i = mNodesDone; i < nodes; i++) {
				Node &node = mNodes[mUsed.at(i)];
				if(node.known) continue;		// not by its number, that may be from an attempt that failed
				const DataBase::Id parent = mNodes.at(node.parent).id;
				query.bindValue(0, node.name);
				query.bindValue(1, parent);
				query.bindValue(2, FolderRecord::FR_FOLDER);
				if(!query.exec()) return false;
				find.bindValue(0, parent);
				find.bindValue(1, node.name);
				if(!find.exec() || !find.next()) return false;
				node.id = find.value(0).toLongLong();
				find.finish();
			}

			query.prepare("INSERT OR IGNORE INTO Entry (filename, folder, generictype, filesize, mtime, status) VALUES (?, ?, ?, ?, ?, ?)");
			for(qsizetype i = file; i < files; i++) {
				const NewFile			&added = mNewFiles.at(i);
				const FileType::Generic type  = FileType::fromFileName(added.file.name);
				query.bindValue(0, added.file.name);
				query.bindValue(1, mNodes.at(added.folder).id);
				query.bindValue(2, static_cast<int>(type));
				query.bindValue(3, added.file.size);
				query.bindValue(4, added.file.modified);
				query.bindValue(5, !mSelection.reads(added.file.name) ? EntryRecord::ES_OK : EntryRecord::ES_PENDING);
				if(!query.exec()) return false;
				if((type == FileType::GT_VIDEO) && (query.numRowsAffected() > 0) && !FilmRecord::store(&db, query.lastInsertId().toLongLong(), added.file.name)) return false;
			}
			return true;
		});
		if(!done) return catalogError();

		mMedium	   = mNodes.constFirst().id;
		mInCatalog = true;
		mNodesDone = nodes;
		file	   = files;
	}
	mNewFiles.clear();
	emit entered();

	return Succeeded;
}

bool ScanJob::loadPaths(DataBase &db)
{
	return attempt(db, false, [&] {
		mPaths.clear();
		mInside.clear();
		mAlbums.clear();
		QSet<DataBase::Id> holding;		// chosen files, also if they are gone: what shared their picture is there
		for(const EntryRef &file : std::as_const(mPart.files)) {
			holding << file.folder;
			if(FileType::fromFileName(file.name) == FileType::GT_AUDIO) mAlbums << file.folder;
		}
		QSqlQuery query = db.newQuery();
		query.setForwardOnly(true);
		query.prepare("WITH RECURSIVE Tree (id, path, inside) AS (SELECT id, '', 0 FROM Folder WHERE id = ? "
					  "UNION ALL SELECT f.id, t.path || f.name || '/', t.id FROM Folder f JOIN Tree t ON f.parent = t.id) SELECT id, path, inside FROM Tree");
		query.addBindValue(mMedium);
		if(!query.exec()) return false;
		while(query.next()) {		// parents come first
			const DataBase::Id id = query.value(0).toLongLong();
			if(mWhole.contains(id) || mInside.contains(query.value(2).toLongLong())) mInside << id;
			if(!isPart() || mInside.contains(id) || holding.contains(id)) mPaths.insert(id, query.value(1).toString());
		}
		return !query.lastError().isValid();
	});
}

// The next files behind "last", enough for a portion. In the order of their
// numbers, which is the one they have on the disk.
bool ScanJob::nextTasks(DataBase &db, const QString &where, DataBase::Id &last, double portion, QList<Task> &tasks)
{
	const DataBase::Id start = last;

	return attempt(db, false, [&] {
		double size = 0.0;

		tasks.clear();
		last = start;
		// In steps: while a query runs nobody can write, and there may be a million files
		// of another medium before the first of this one
		const int step = 5000;
		for(int rows = step; (rows == step) && (size < portion) && !isCancelled();) {
			QSqlQuery query = db.newQuery();
			query.setForwardOnly(true);
			rows = 0;
			// "status <> 0" lets SQLite use the small index of unfinished files
			query.prepare("SELECT id, folder, filename, generictype, status, filesize FROM Entry WHERE status <> 0 AND " + where + " AND id > ? ORDER BY id LIMIT ?");
			query.addBindValue(last);
			query.addBindValue(step);
			if(!query.exec()) return false;
			while((size < portion) && !isCancelled() && query.next()) {
				rows++;
				last = query.value(0).toLongLong();
				const auto path = mPaths.constFind(query.value(1).toLongLong());
				if((path == mPaths.constEnd()) || !mSelection.contains(query.value(2).toString())) continue;		// of another medium, or not wanted
				const FileType::Generic type = static_cast<FileType::Generic>(query.value(3).toInt());
				// Of a part: one of its files may have had the picture of its album, then the others wait for a new one
				if(isPart() && !mInside.contains(query.value(1).toLongLong()) && !mChosenFiles.contains(last) && (!mAlbums.contains(query.value(1).toLongLong()) || (type != FileType::GT_AUDIO) || (query.value(4).toInt() != EntryRecord::ES_PENDING))) continue;
				tasks << Task{last, query.value(1).toLongLong(), query.value(2).toString(), type, query.value(5).toLongLong(), *path + query.value(2).toString(), isOldComic(type, query.value(2).toString()) ? FileType::GT_COMIC : type, query.value(4).toInt()};
				size += Pace::effort(tasks.constLast().type);
			}
			if((size < portion) && !isCancelled() && query.lastError().isValid()) return false;
		}
		return true;
	});
}

bool ScanJob::setStatus(DataBase &db, const QList<Task> &tasks, int status)
{
	QSqlQuery query = db.newQuery();

	query.prepare("UPDATE Entry SET status = ? WHERE id = ? AND folder = ? AND filename = ?");
	for(const Task &task : tasks) {
		query.bindValue(0, status);
		query.bindValue(1, task.id);
		query.bindValue(2, task.folder);
		query.bindValue(3, task.name);
		if(!query.exec()) return false;
	}
	return true;
}

// What the catalog knows of them so far
bool ScanJob::loadBefore(DataBase &db, QList<Task> &tasks)
{
	return attempt(db, false, [&] {
		QSqlQuery query = db.newQuery();
		QSqlQuery frames = db.newQuery(), title = db.newQuery();
		title.prepare("SELECT timems FROM Preview WHERE entry = ? AND kind = 0 AND timems > 0");
		query.prepare("SELECT fingerprint, curated FROM Entry WHERE id = ? AND folder = ? AND filename = ?");
		frames.prepare("SELECT timems FROM Preview WHERE entry = ? AND kind = 2 ORDER BY position");
		for(Task &task : tasks) {
			query.bindValue(0, task.id);
			query.bindValue(1, task.folder);
			query.bindValue(2, task.name);
			if(!query.exec()) return false;
			if(query.next()) {
				task.fingerprint = query.value(0).toByteArray();
				task.curated	 = query.value(1).toInt();
			}
			query.finish();
			task.times.clear();
			title.bindValue(0, task.id);
			if(!title.exec()) return false;
			task.title = title.next() ? title.value(0).toLongLong() : 0;
			title.finish();
			if(task.curated == 0) continue;
			frames.bindValue(0, task.id);
			if(!frames.exec()) return false;
			while(frames.next()) task.times << frames.value(0).toLongLong();
		}
		return true;
	});
}

bool ScanJob::store(DataBase &db, const Task &task, const MediaResult &result)
{
	QSqlQuery query = db.newQuery();

	// Somebody has edited its pictures while it was read: these are older than that
	query.prepare("SELECT 1 FROM Entry WHERE id = ? AND folder = ? AND filename = ? AND curated <> ?");
	query.addBindValue(task.id);
	query.addBindValue(task.folder);
	query.addBindValue(task.name);
	query.addBindValue(task.curated);
	if(!query.exec()) return false;
	if(query.next()) {
		query.finish();
		return setStatus(db, {task}, EntryRecord::ES_OUTDATED);
	}
	query.finish();

	query.prepare("UPDATE Entry SET status = ?, error = ?, fingerprint = ?, generictype = ? WHERE id = ? AND folder = ? AND filename = ?");
	// A disk that delivers only a part may do better next time: without fingerprint it
	// is read again then. A CD with scratches hardly does, that is tried only when the medium
	// is refreshed. In any case the user has to know,
	// even if there is a picture.
	const bool partly = result.ok && result.unread && !mOptical;
	query.addBindValue(result.hasProblem() ? EntryRecord::ES_FAILED : EntryRecord::ES_OK);
	query.addBindValue(!result.ok ? QVariant(result.error) : result.unread ? QVariant(tr("Only a part of the file could be read"))
					   : result.tooSlow ? QVariant(tr("Reading took too long, some pictures or details may be missing")) : QVariant());
	query.addBindValue((result.fingerprint.isEmpty() || partly || (result.unread && !result.ok)) ? QVariant() : QVariant(db.cipher().hash(result.fingerprint)));
	query.addBindValue(static_cast<int>(result.fingerprint.isEmpty() && !result.ok ? task.type : result.type));
	query.addBindValue(task.id);
	query.addBindValue(task.folder);
	query.addBindValue(task.name);
	if(!query.exec()) return false;
	if(query.numRowsAffected() == 0) return true;		// another program removed it
	// its name did not say that it is a film
	if((result.type == FileType::GT_VIDEO) && (task.type != FileType::GT_VIDEO) && !FilmRecord::store(&db, task.id, task.name)) return false;

	// Nobody knows what is in it now, so what is known from before stays. The file may
	// even be gone for good, then nothing else is left of it.
	if(!result.ok && (result.unread || result.fingerprint.isEmpty())) return true;
	if(partly) {
		query.prepare("SELECT 1 FROM Preview WHERE entry = ? LIMIT 1");
		query.addBindValue(task.id);
		if(!query.exec()) return false;
		if(query.next()) return true;
		query.finish();
	}

	// It could not all be read, and last time there was more
	const bool same = !task.fingerprint.isEmpty() && (task.fingerprint == db.cipher().hash(result.fingerprint));
	if(result.ok && same && (result.unread || result.tooSlow)) {
		query.prepare("SELECT count(*) FROM Preview WHERE entry = ?");
		query.addBindValue(task.id);
		if(!query.exec() || !query.next()) return false;
		if(query.value(0).toLongLong() > result.previews.size()) return true;
		query.finish();
	}

	// The same file as before, only with other settings: what was there is better than nothing
	if(!result.ok && same) return true;

	// chosen by hand, and nobody could choose again now
	if(!result.ok && (task.curated > 0)) return true;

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
			const MediaPreview thumb = ThumbnailRecord::thumbFrom(frame, chosen, mSettings.media(task.name, result.type));
			for(MediaPreview &preview : previews) {
				if((preview.kind == MediaPreview::Thumb) && !thumb.jpeg.isEmpty()) preview = thumb;
			}
			break;
		}
	}

	// others may show the picture of this one
	if(((task.type == FileType::GT_AUDIO) || (task.type == FileType::GT_UNKNOWN)) && !releaseCover(db, task.id, result.previews.isEmpty() ? QByteArray() : db.cipher().hash(result.coverKey))) return false;

	// the small picture is better than none
	if(!result.ok && (task.status == EntryRecord::ES_PARTIAL)) return true;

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

	const DataBase::Id cover = result.coverKey.isEmpty() ? 0 : mCovers.value({task.folder, db.cipher().hash(result.coverKey)});
	return result.codec.isEmpty() || EntryDetail::save(&db, task.id, result, cover);
}

// The picture of this file disappears, unless the new one is the same: those that
// show it as well are read again
bool ScanJob::releaseCover(DataBase &db, DataBase::Id entry, const QByteArray &newKey)
{
	QSqlQuery query = db.newQuery();

	query.prepare("SELECT coverkey FROM Detail WHERE entry = ? AND cover = entry");
	query.addBindValue(entry);
	if(!query.exec()) return false;
	if(!query.next()) return true;
	const bool same = !newKey.isEmpty() && (query.value(0).toByteArray() == newKey);
	query.finish();
	if(same) return true;

	// "cover <> entry" lets SQLite use the small index of these files
	query.prepare("UPDATE Entry SET status = 1 WHERE status = 0 AND id IN (SELECT entry FROM Detail WHERE cover = ? AND cover <> entry)");
	query.addBindValue(entry);
	return query.exec();
}

// The pictures that are already there for the albums in this portion
bool ScanJob::loadCovers(DataBase &db, const QList<Task> &tasks)
{
	QSet<DataBase::Id> folders;
	for(const Task &task : tasks) if((task.type == FileType::GT_AUDIO) && !mCoverFolders.contains(task.folder)) folders << task.folder;
	if(folders.isEmpty()) return true;
	if(mCoverFolders.size() > 10000) {
		mCovers.clear();
		mCoverFolders.clear();
		for(const Task &task : tasks) if(task.type == FileType::GT_AUDIO) folders << task.folder;
	}

	return attempt(db, false, [&] {
		QSqlQuery query = db.newQuery();
		query.prepare("SELECT d.entry, d.coverkey FROM Entry e JOIN Detail d ON d.entry = e.id WHERE e.folder = ? AND e.generictype = 4 AND e.status = 0 AND d.cover = d.entry AND d.coverkey IS NOT NULL");
		for(DataBase::Id folder : std::as_const(folders)) {
			query.bindValue(0, folder);
			if(!query.exec()) return false;
			while(query.next()) mCovers.insert({folder, query.value(1).toByteArray()}, query.value(0).toLongLong());
			if(query.lastError().isValid()) return false;
			mCoverFolders << folder;
		}
		return true;
	});
}

int ScanJob::mostThreads()
{
	return qMax(1, QThread::idealThreadCount());
}

// One reader on a CD: the head would only jump back and forth. On a disk one reads and
// the others work on what it has read, see mDrive. More than a few are faster only
// if the drive keeps up, and each needs memory for its picture.
int ScanJob::threads() const
{
	const int wanted = mThreads;
	const int most	 = (mKind == Drive::Flash) ? 4 : ((mKind == Drive::Solid) && !mNetwork) ? 16 : 6;

	if(mKind == Drive::Optical) return 1;
	return (wanted > 0) ? qMin(wanted, mostThreads()) : qBound(1, mostThreads() / mShare, most);
}

// Step 3: previews and details of everything that is not read yet
Job::Result ScanJob::readFiles(DataBase &db)
{
	mState		= JobProgress();
	mState.step = tr("Previews and details");
	mState.estimates = true;
	report(mState, true);
	if(!loadPaths(db)) return catalogError();

	const double all  = std::numeric_limits<double>::max();
	QList<Task>	 suspects, failed, crashed, again;
	double		 total = 0.0, done = 0.0;

	// Only what is left over from before. A file without fingerprint could not even
	// be opened, e.g. because another program locked it: that is worth another try,
	// a damaged one when the medium is refreshed: a newer version may be able to read
	// it. With an empty fingerprint the program ended while it was read alone. The first
	// time that may have been a power cut, after that it is read only on demand.
	const auto collect = [&](const QString &where, QList<Task> &tasks) {
		DataBase::Id last = 0;
		return nextTasks(db, where, last, all, tasks);
	};
	QList<Task> open;		// only of a part
	QList<Task> damaged;
	if(isPart()) {
		for(const char *where : {"status = 1", "status = 5", "status = 6"}) {		// all at once would be sorted again and again
			QList<Task> some;
			if(!collect(where, some)) return isCancelled() ? Cancelled : catalogError();
			open << some;
		}
	}
	// chosen files are read on demand, too
	if(!mChosenFiles.isEmpty() && !mRetryFailed && !mRetryDamaged) {
		if(!collect("status = 3 AND length(fingerprint) > 0", damaged)) return isCancelled() ? Cancelled : catalogError();
		damaged.removeIf([this](const Task &task) { return !mChosenFiles.contains(task.id); });
	}
	const bool ok = collect((mRetryFailed || !mChosenFiles.isEmpty()) ? "(status = 2 OR (status = 3 AND length(fingerprint) = 0))" : "status = 2", suspects)
					&& collect((mRetryFailed || mRetryDamaged) ? "status = 3 AND ifnull(length(fingerprint), 1) > 0" : "status = 3 AND fingerprint IS NULL", failed)
					&& collect("status = 4 AND length(fingerprint) = 0", crashed)
					&& collect("status = 4 AND ifnull(length(fingerprint), 1) > 0", again)
					&& attempt(db, false, [&] {
		if(!mRetryFailed) suspects.removeIf([this](const Task &task) { return (task.status == EntryRecord::ES_FAILED) && !mChosenFiles.contains(task.id); });
		failed << damaged;
		damaged.clear();		// this may be tried again
		QSqlQuery query = db.newQuery();
		total		 = 0.0;
		mState.total = suspects.size() + failed.size() + again.size();
		mPace.clear();
		if(isPart()) mState.total += open.size();
		for(const QList<Task> *tasks : {&again, &suspects, &failed, &open}) {
			for(const Task &task : *tasks) {
				total += Pace::effort(task.type);
				mPace.addTotal(task.counted, 1, task.size);
			}
		}
		if(isPart()) return true;
		query.prepare("WITH RECURSIVE Tree (id) AS (SELECT ? UNION ALL SELECT f.id FROM Folder f JOIN Tree t ON f.parent = t.id) "
					  "SELECT generictype, count(*), sum(filesize) FROM Entry WHERE status <> 0 AND status IN (1, 5, 6) AND folder IN (SELECT id FROM Tree) GROUP BY generictype");
		query.addBindValue(mMedium);
		if(!query.exec()) return false;
		while(query.next()) {
			const FileType::Generic type  = static_cast<FileType::Generic>(query.value(0).toInt());
			const qint64			files = query.value(1).toLongLong();
			mState.total += files;
			total += files * Pace::effort(type);
			mPace.addTotal(type, files, query.value(2).toLongLong());
		}
		return !query.lastError().isValid();
	});
	if(isCancelled()) return Cancelled;
	if(!ok) return catalogError();

	if(!again.isEmpty()) {
		const bool marked = attempt(db, true, [&] {
			QSqlQuery mark = db.newQuery();
			mark.prepare("UPDATE Entry SET status = 2, fingerprint = x'' WHERE id = ? AND folder = ? AND filename = ?");
			for(const Task &task : std::as_const(again)) {
				mark.bindValue(0, task.id);
				mark.bindValue(1, task.folder);
				mark.bindValue(2, task.name);
				if(!mark.exec()) return false;
			}
			return true;
		});
		if(!marked) return catalogError();
		suspects << again;
	}
	if(!crashed.isEmpty()) {
		if(!loadBefore(db, crashed)) return catalogError();
		const bool marked = attempt(db, true, [&] {
			QSqlQuery mark = db.newQuery();
			mark.prepare("UPDATE Entry SET fingerprint = x'' WHERE id = ?");
			for(const Task &task : std::as_const(crashed)) {
				MediaResult result;
				result.error = tr("Thumbarium crashed while reading this file, it is skipped");
				mark.bindValue(0, task.id);
				if(!store(db, task, result) || !mark.exec()) return false;
			}
			return true;
		});
		if(!marked) return catalogError();
		mState.errors += static_cast<int>(crashed.size());
	}

	mClock.start();
	mPace.start(0);
	mState.fraction = 0.0;
	showPace(mState);
	report(mState, true);

	const auto portion = [this] { return threads() * 12.0; };

	// If the medium disappears it is tried again, as soon as it is there
	const auto read = [&](const std::function<bool(QList<Task> &)> &fetch, int readers, bool alone, bool &empty) {
		QSet<DataBase::Id> stored;		// before it disappeared, they may be in a fixed list
		for(;;) {
			QList<Task> tasks;
			if(!fetch(tasks)) return catalogError();
			if(isCancelled()) return Cancelled;
			empty = tasks.isEmpty();
			tasks.removeIf([&stored](const Task &task) { return stored.contains(task.id); });
			if(tasks.isEmpty()) return Succeeded;
			const Result res = readShared(db, tasks, readers, alone, done, total);
			if(!mLost) return res;
			stored += mStored;
			if(!waitForMedium()) return isCancelled() ? Cancelled : fail(lostText());
		}
	};

	DataBase::Id shown = 0;		// the preferred folder, once it is done
	// Never read, then outdated, then the photos of which version 0.6 read only a small picture.
	// An album may lose its picture in the second step, hence the first one again.
	const auto pass = [&](const char *where) {
		DataBase::Id last  = 0;
		for(bool empty = false; !empty;) {
			const DataBase::Id preferred = mPreferred;
			if((preferred != shown) && mPaths.contains(preferred)) {
				// all at once, looking for the next ones takes long in a large folder
				QList<Task> wanted;
				if(!collect(QString("folder = %1 AND +status IN (1, 5, 6)").arg(preferred), wanted)) return catalogError();
				for(qsizetype i = 0; (i < wanted.size()) && (mPreferred == preferred);) {
					QList<Task> part;
					for(double size = 0.0; (i < wanted.size()) && (size < portion() / 4); i++) {
						part << wanted.at(i);
						size += Pace::effort(wanted.at(i).type);
					}
					bool		 none = false;
					const Result res  = read([&](QList<Task> &tasks) { tasks = part; return true; }, threads(), false, none);
					if(res != Succeeded) return res;
				}
				if(isCancelled()) return Cancelled;
				if(mPreferred == preferred) shown = preferred;
				continue;
			}

			DataBase::Id next = last;
			const Result res = read([&](QList<Task> &tasks) {
				next = last;
				return nextTasks(db, where, next, portion(), tasks);
			}, threads(), false, empty);
			if(res != Succeeded) return res;
			last = next;
		}
		return Succeeded;
	};
	for(const char *where : {"status = 1", "status = 5", "status = 1", "status = 6"}) {
		const Result res = pass(where);
		if(res != Succeeded) return res;
	}

	bool empty = false;
	for(qsizetype i = 0; i < failed.size();) {
		QList<Task> part;
		for(double size = 0.0; (i < failed.size()) && (size < portion()); i++) {
			part << failed.at(i);
			size += Pace::effort(failed.at(i).type);
		}
		if(isCancelled()) return Cancelled;
		mRetried += static_cast<int>(part.size());		// from here on they are not unreadable any more, even if it is paused
		const Result res = read([&](QList<Task> &tasks) { tasks = part; return true; }, threads(), false, empty);
		if(res != Succeeded) return res;
	}

	// one of these made the program crash last time: read them one by one, so
	// that a second crash shows which
	for(const Task &task : std::as_const(suspects)) {
		const Result res = read([&](QList<Task> &tasks) { tasks = {task}; return true; }, 1, true, empty);
		if(res != Succeeded) return res;
	}

	// one of these may have had the picture of its album
	return (failed.isEmpty() && suspects.isEmpty()) ? Succeeded : pass("status = 1");
}

// what a file goes back to if it was not read after all
static int waiting(int before)
{
	return ((before == EntryRecord::ES_OUTDATED) || (before == EntryRecord::ES_PARTIAL)) ? before : static_cast<int>(EntryRecord::ES_PENDING);
}

// A file that may crash the program is read while nothing else is, in any job: or else
// the next start would suspect the wrong one
Job::Result ScanJob::readShared(DataBase &db, const QList<Task> &tasks, int threads, bool alone, double &done, double total)
{
	static QReadWriteLock everybody;

	while(!(alone ? everybody.tryLockForWrite(500) : everybody.tryLockForRead(500))) if(isCancelled()) return Cancelled;
	const Result result = readPortion(db, tasks, threads, alone, done, total);
	everybody.unlock();
	return result;
}

Job::Result ScanJob::readPortion(DataBase &db, QList<Task> tasks, int threads, bool alone, double &done, double total)
{
	mLost = false;
	mStored.clear();

	// the mark must be on the disk before a file can do any harm
	const int working = alone ? EntryRecord::ES_SUSPECT : EntryRecord::ES_WORKING;
	if(!attempt(db, true, [&] { return setStatus(db, tasks, working); }) || !loadCovers(db, tasks) || !loadBefore(db, tasks)) return catalogError();

	QList<MediaResult>	results(tasks.size());
	QList<bool>			finished(tasks.size(), false);
	QList<Pace::File>	measured(tasks.size());		// how long each took
	QMutex				mutex;
	QString				current;
	FileType::Generic	currentType = FileType::GT_UNKNOWN;
	QList<qsizetype>	busy;			// being read, the latest last
	qint64				count  = 0;
	double				effortDone = 0.0;
	int					errors = 0;
	QThreadPool			pool;
	const Cipher		cipher = db.cipher();		// that one loses its key while it connects again
	QHash<CoverKey, qsizetype> claimed;		// covers, and who in this portion takes care of them

	pool.setMaxThreadCount(threads);
	const auto start = [&](qsizetype i) {
		pool.start([&, i] {
			if(isCancelled()) return;
			const auto begun = [&, i] {
				QMutexLocker lock(&mutex);
				busy.removeAll(i);
				busy << i;
			};
			begun();
			const auto over = qScopeGuard([&, i] {
				QMutexLocker lock(&mutex);
				busy.removeAll(i);
			});

			qint64		  held = 0, waited = 0;
			QElapsedTimer sinceBegun, holding;
			sinceBegun.start();

			// these are in memory as a whole, several at once could be too much
			static QMutex			 largeFile;
			std::unique_lock<QMutex> turn(largeFile, std::defer_lock);
			const FileType::Generic	 type  = tasks.at(i).type;
			const QString			 file  = FolderListing::filePath(mPath, tasks.at(i).path);
			// of a comic only one page is read. One without an ending may turn out to be a photo
			const bool				 whole = (type == FileType::GT_DOCUMENT) || (type == FileType::GT_FONT) || (type == FileType::GT_IMAGE) || (type == FileType::GT_RAWIMAGE) || (type == FileType::GT_UNKNOWN);
			const qint64			 size  = (whole || (type == FileType::GT_COMIC)) ? QFileInfo(file).size() : 0;		// a damaged comic is
			const auto				 alone = [&] {
				if(turn.owns_lock()) return true;
				QElapsedTimer waiting;
				waiting.start();
				while(!turn.try_lock_for(std::chrono::milliseconds(100))) if(isCancelled()) return false;
				waited += waiting.elapsed();
				begun();		// it was only waiting before
				return true;
			};
			if(whole && (size > LargeFile) && !alone()) return;

			// A slow drive needs its time to deliver a large one, and with USB 2 all threads
			// together get 20 MB/s. Here 0.5 MB/s for each.
			const qint64  timeout = FileTimeout + qMin(size, MostInMemory) / 500;
			QElapsedTimer timer, wholeTime;
			timer.start();
			wholeTime.start();
			std::atomic<bool> timedOut{false};		// RAW files ask from two threads
			const auto stop		= [&] {
				if((timer.elapsed() > timeout) || ((type == FileType::GT_VIDEO) && (wholeTime.elapsed() > FilmTimeout))) timedOut = true;
				return timedOut || isCancelled();
			};

			// waiting for the others does not count
			ReadOptions options;
			options.times	  = tasks.at(i).times;
			options.title	  = tasks.at(i).title;
			options.progress  = [&] { timer.restart(); };
			options.large	  = [&] {
				if(!alone()) return false;
				timer.restart();
				return true;
			};
			options.wantCover = [&, i](const QByteArray &key) {
				const CoverKey wanted(tasks.at(i).folder, cipher.hash(key));
				QMutexLocker   lock(&mutex);
				// its own one may be missing, if two programs did this at the same time
				if(mCovers.value(wanted, tasks.at(i).id) != tasks.at(i).id) return false;
				if(claimed.value(wanted, i) != i) return false;
				claimed.insert(wanted, i);
				return true;
			};
			if(mKind == Drive::HardDisk) {
				options.begin = [&] {
					QElapsedTimer waiting;
					waiting.start();
					while(!mDrive->tryLock(100)) if(isCancelled()) return false;
					waited += waiting.elapsed();
					holding.start();
					begun();
					timer.restart();
					wholeTime.restart();
					return true;
				};
				options.end = [&] {
					held += holding.elapsed();
					mDrive->unlock();
				};
			}

			MediaResult result = MediaReader::read(file, type, [&](FileType::Generic real) { return mSettings.media(tasks.at(i).name, real); }, stop, options);
			// Stays pending: an error is not its fault, and a film may have got
			// only some of its pictures
			if(isCancelled()) return;
			if(timedOut && !result.ok) result.error = tr("Reading took too long");
			result.tooSlow = result.tooSlow || timedOut;

			QMutexLocker lock(&mutex);
			if(result.hasProblem()) errors++;
			results[i]	= result;
			measured[i] = {tasks.at(i).counted, tasks.at(i).size, held, sinceBegun.elapsed() - waited};
			finished[i] = true;
			effortDone += Pace::effort(tasks.at(i).type);
			count++;
		});
	};
	for(qsizetype i = 0; i < tasks.size(); i++) start(i);

	// What is done already, as a single large file may hold up the others for minutes.
	// Music waits for the end: its files share their pictures.
	QList<bool>	  stored(tasks.size(), false);
	QElapsedTimer sinceStored;
	bool		  canStore = true;
	const auto	  storeSome = [&] {
		QList<qsizetype> ready;
		{
			QMutexLocker lock(&mutex);
			for(qsizetype i = 0; i < tasks.size(); i++) {
				const FileType::Generic type = tasks.at(i).type;
				if(!finished.at(i) || stored.at(i) || (type == FileType::GT_AUDIO) || (type == FileType::GT_UNKNOWN)) continue;
				if(!results.at(i).unread && results.at(i).coverKey.isEmpty()) ready << i;
			}
		}
		// without the medium the results mean nothing, see below
		if(ready.isEmpty() || !isMediumThere()) return;
		canStore = attempt(db, true, [&] {
			for(qsizetype i : std::as_const(ready)) if(!store(db, tasks.at(i), results.at(i))) return false;
			return true;
		});
		if(!canStore) return;		// tried once more at the end, that tells what is wrong

		QMutexLocker	  lock(&mutex);
		QList<Pace::File> read;
		for(qsizetype i : std::as_const(ready)) {
			read << measured.at(i);
			const MediaResult &result = results.at(i);
			const double	   size	  = Pace::effort(tasks.at(i).type);
			stored[i]	= true;
			mStored << tasks.at(i).id;
			effortDone -= size;
			done	   += size;
			count--;
			mState.count++;
			if(result.hasProblem()) {
				errors--;
				mState.errors++;
			}
		}
		lock.unlock();
		mPace.add(read, threads, mClock.elapsed());
		emit this->stored();
	};

	JobProgress state = mState;
	const auto	wait  = [&] {
		sinceStored.start();
		while(!pool.waitForDone(100)) {
			if(canStore && !isCancelled() && (sinceStored.elapsed() >= mStoreInterval)) {
				storeSome();
				sinceStored.start();
			}
			QMutexLocker lock(&mutex);
			if(!busy.isEmpty()) {
				current		= tasks.at(busy.constLast()).path;
				currentType = tasks.at(busy.constLast()).type;
			}
			state.item	   = current;
			state.type	   = currentType;
			state.count	   = mState.count + count;
			state.errors   = mState.errors + errors;
			state.fraction = (total > 0.0) ? (done + effortDone) / total : 1.0;
			lock.unlock();
			showPace(state);
			report(state);
		}
	};
	wait();

	// Somebody took the medium away: that says nothing about the files
	// that could not be read, and a film may have got only some of its pictures
	mLost = !isMediumThere();

	// It may have been away for a moment only. What it did not deliver is read once
	// more, on a CD only what could not even be opened: scratches take long enough.
	QList<qsizetype> again;
	for(qsizetype i = 0; !mLost && (i < tasks.size()); i++) {
		const MediaResult &result = results.at(i);
		if(!finished.at(i) || stored.at(i) || !result.unread || (mOptical && !result.fingerprint.isEmpty())) continue;
		again << i;
		finished[i] = false;
		effortDone -= Pace::effort(tasks.at(i).type);
		if(result.hasProblem()) errors--;
		count--;
	}
	if(!again.isEmpty()) {
		for(int i = 0; (i < 5) && !isCancelled(); i++) msleep(100);
		for(qsizetype i : std::as_const(again)) start(i);
		wait();
		mLost = !isMediumThere();
	}
	if(mLost) {
		finished.fill(false);
		errors	   = 0;
		count	   = 0;
		effortDone = 0.0;
	}

	// 0: the picture is damaged, nobody needs to try again
	for(auto it = claimed.cbegin(); it != claimed.cend(); ++it) {
		if(finished.at(it.value())) mCovers.insert(it.key(), results.at(it.value()).previews.isEmpty() ? 0 : tasks.at(it.value()).id);
	}
	// who relied on a file that was not read after all has to wait as well
	for(qsizetype i = 0; i < tasks.size(); i++) {
		if(!finished.at(i) || results.at(i).coverKey.isEmpty() || mCovers.contains({tasks.at(i).folder, cipher.hash(results.at(i).coverKey)})) continue;
		finished[i] = false;
		if(results.at(i).hasProblem()) errors--;
		count--;
		effortDone -= Pace::effort(tasks.at(i).type);
	}

	const bool ok = attempt(db, true, [&] {
		for(qsizetype i = 0; i < tasks.size(); i++) {
			if(stored.at(i)) continue;
			if(!(finished.at(i) ? store(db, tasks.at(i), results.at(i)) : setStatus(db, {tasks.at(i)}, waiting(tasks.at(i).status)))) return false;
		}
		return true;
	});
	if(!ok) return catalogError();

	QList<Pace::File> read;
	for(qsizetype i = 0; i < tasks.size(); i++) if(finished.at(i) && !stored.at(i)) read << measured.at(i);
	mPace.add(read, threads, mClock.elapsed());
	showPace(mState);

	done			+= effortDone;
	mState.count	+= count;
	mState.errors	+= errors;
	mState.item		 = current;
	mState.type		 = currentType;
	mState.fraction	 = (total > 0.0) ? done / total : 1.0;
	report(mState);
	emit this->stored();

	return isCancelled() ? Cancelled : Succeeded;
}
