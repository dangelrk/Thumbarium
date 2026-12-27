// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "database.h"

#include <QDeadlineTimer>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QWaitCondition>
#include <QDebug>

#include <QUuid>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QDir>
#include <QStringList>

#include "catalogsettings.h"
#include "entrydetail.h"
#include "entrymeta.h"
#include "entryrecord.h"
#include "filmrecord.h"
#include "mediumrecord.h"
#include "folderrecord.h"
#include "thumbnailrecord.h"

#include <filesystem>
#include <system_error>

// "Thmb" in the header of the SQLite file, tells catalogs from other databases
static const int ApplicationId = 0x54686d62;
static const int SchemaVersion = 5;

// tells the size of all pictures without reading them
static const char *PreviewIndex = "CREATE INDEX PreviewBytes ON Preview (entry, length(image))";

// the files that show the picture of another one
static const char *CoverIndex = "CREATE INDEX DetailCover ON Detail (cover) WHERE cover <> entry";

// SQLite lets only one write, and the others only try now and then. With several media
// being read somebody could wait for very long, so here they queue up.
class WriteTurn
{
	public:
		static std::shared_ptr<WriteTurn> of(const QString &file)
		{
			static QMutex									  mutex;
			static QHash<QString, std::shared_ptr<WriteTurn>> all;

			const QString path = QFileInfo(file).canonicalFilePath();
			QMutexLocker  lock(&mutex);
			std::shared_ptr<WriteTurn> &turn = all[path.isEmpty() ? file : path];
			if(turn == nullptr) turn = std::make_shared<WriteTurn>();
			return turn;
		}

		bool enter(int ms)
		{
			const QDeadlineTimer end(ms);
			QMutexLocker		 lock(&mMutex);
			const quint64		 number = ++mLast;

			mQueue << number;
			while(mQueue.constFirst() != number) {
				if(mNext.wait(&mMutex, end) || (mQueue.constFirst() == number)) continue;
				mQueue.removeOne(number);
				return false;
			}
			return true;
		}

		void leave()
		{
			QMutexLocker lock(&mMutex);
			mQueue.removeFirst();
			mNext.wakeAll();
		}

	private:
		QMutex		   mMutex;
		QWaitCondition mNext;
		QList<quint64> mQueue;		// the first one writes
		quint64		   mLast = 0;
};

bool DataBase::enterTurn()
{
	std::shared_ptr<WriteTurn> turn = WriteTurn::of(mFileName);

	mBusy = !turn->enter(mPatience);
	if(!mBusy) mTurn = turn;
	return !mBusy;
}

void DataBase::leaveTurn()
{
	if(mTurn != nullptr) mTurn->leave();
	mTurn.reset();
}

DataBase::DataBase()
{
	mActiveTransaction = false;
	mSettings          = new CatalogSettings;
}

DataBase::~DataBase()
{
	close();
	delete mSettings;

	if(!mConnName.isEmpty()) {
		mHandle = QSqlDatabase();		// drop the last reference first
		QSqlDatabase::removeDatabase(mConnName);
	}
}

// every catalog has its own settings; never carry them over from the last one
void DataBase::resetSettings()
{
	delete mSettings;
	mSettings = new CatalogSettings;
}

bool DataBase::init()
{
	QUuid uuid = QUuid::createUuid();

	mConnName = uuid.toString();
	mHandle = QSqlDatabase::addDatabase("QSQLITE", mConnName);

	return isValid();
}

// The lower eight bits tell the kind: SQLITE_BUSY, SQLITE_LOCKED
static bool isBusyCode(const QString &code)
{
	const int kind = code.toInt() & 0xff;
	return (kind == 5) || (kind == 6);
}

// settings every connection needs
bool DataBase::prepareConnection(QSqlQuery &query)
{
	// no WAL: the catalog has to stay a single file that can be copied.
	// Without spilling, readers are only locked out for the commit itself.
	return query.exec("PRAGMA foreign_keys = ON")
		   && query.exec("PRAGMA journal_mode = DELETE")
		   && query.exec("PRAGMA cache_spill = OFF");
}

bool DataBase::open(const QString &password)
{
	mError.clear();
	mNeedsPassword = false;

	if(!isValid() || mFileName.isEmpty() || !QFile::exists(mFileName)) {
		mError = tr("The file does not exist.");
		return false;
	}

	mHandle.setDatabaseName(mFileName);
	mHandle.setConnectOptions(QString("QSQLITE_BUSY_TIMEOUT=%1").arg(mPatience));
	if(!mHandle.open()) {
		mError = mHandle.lastError().text();
		return false;
	}

	// All in one go: with the first look nobody can lock it any more until the end. In
	// between, a busy catalog would seem to be a damaged one.
	QSqlQuery(mHandle).exec("BEGIN");
	const int application = pragma("application_id");
	mBusy = false;
	if((application < 0) && !mError.isEmpty()) {
		mBusy = true;		// nobody knows what it is
	} else if(application != ApplicationId) {
		mError = tr("This is not a Thumbarium catalog.");
	} else if(pragma("user_version") > SchemaVersion) {
		mError = tr("The catalog was made by a newer version of Thumbarium.");
	} else if(pragma("user_version") < SchemaVersion) {
		mError = tr("The catalog was made by an older version of Thumbarium. Please make a new one and read the media again.");
	} else {
		const Cipher::Result result = mCipher.load(this, password);
		resetSettings();
		if((result == Cipher::Ready) && mSettings->load(this)) {
			QSqlQuery  query(mHandle);
			const bool films = query.exec("SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'Film'") && query.next();
			query.finish();
			if(query.exec("COMMIT") && prepareConnection(query) && (films || FilmRecord::addTable(this))) return true;
			mError = query.lastError().text();
			mBusy  = isBusyCode(query.lastError().nativeErrorCode());
			query.clear();
			close();
			return false;
		}

		mNeedsPassword = (result == Cipher::PasswordNeeded) || (result == Cipher::PasswordWrong);
		if(result == Cipher::PasswordNeeded)	 mError = tr("The catalog is protected with a password.");
		else if(result == Cipher::PasswordWrong) mError = tr("The password is wrong.");
		else if(result == Cipher::NoMemory)		 mError = tr("There is not enough memory.");
		else									 mError = tr("The catalog is damaged.");
	}

	close();
	return false;
}

bool DataBase::revive()
{
	{
		QSqlQuery query(mHandle);
		if(isOpen() && query.exec("SELECT count(*) FROM Settings") && query.next()) return true;
	}
	close();
	return open();
}

bool DataBase::create(const QString &password)
{
	mError.clear();
	mNeedsPassword = false;

	if(!isValid() || mFileName.isEmpty()) return false;

	// An existing catalog is only replaced once the new one is complete
	const QString target = mFileName;
	mFileName = QFileInfo(target).absoluteDir().filePath(QUuid::createUuid().toString(QUuid::Id128).left(8) + ".new");		// short, the path may be long
	const bool	  made = createTables(password);
	const QString temporary = mFileName;
	close();
	mFileName = target;

	if(made && replaceBy(temporary) && open()) return true;		// the key is known by now

	if(mCipher.isActive()) Cipher::forget(mCipher.catalog());
	QFile::remove(temporary);
	return false;
}

// QFile::rename() would copy the whole file if it is in use
static bool renameFile(const QString &from, const QString &to)
{
	const auto path = [](const QString &name) {
#ifdef Q_OS_WIN
		return std::filesystem::path(QDir::toNativeSeparators(name).toStdWString());
#else
		return std::filesystem::path(QFile::encodeName(name).toStdString());
#endif
	};
	std::error_code error;

	std::filesystem::rename(path(from), path(to), error);
	return !error;
}

// Puts a finished file in the place of the catalog
bool DataBase::replaceBy(const QString &fileName)
{
	// After a crash there may be a journal: the old catalog needs it to recover, and
	// it would destroy the new one
	const QString journal	 = mFileName + "-journal";
	const QString old		 = fileName + ".old", oldJournal = old + "-journal";
	const bool	  existed	 = QFile::exists(mFileName);
	const bool	  hasJournal = QFile::exists(journal);

	if((existed && !QFileInfo(mFileName).isWritable()) || (existed && !renameFile(mFileName, old))) {
		mError = tr("The existing file cannot be replaced.");
		return false;
	}
	if(hasJournal && !renameFile(journal, oldJournal)) {
		if(existed) renameFile(old, mFileName);
		mError = tr("The existing file cannot be replaced.");
		return false;
	}
	if(!renameFile(fileName, mFileName)) {
		if(hasJournal) renameFile(oldJournal, journal);
		if(existed)	   renameFile(old, mFileName);
		mError = tr("The catalog cannot be written.");
		return false;
	}
	if(existed)	   QFile::remove(old);
	if(hasJournal) QFile::remove(oldJournal);

	return true;
}

bool DataBase::createTables(const QString &password)
{
	mHandle.setDatabaseName(mFileName);
	mHandle.setConnectOptions(QString("QSQLITE_BUSY_TIMEOUT=%1").arg(mPatience));
	if(!mHandle.open()) {
		mError = mHandle.lastError().text();
		return false;
	}

	QStringList statements = {
		QString("PRAGMA page_size = %1").arg(PageSize),
		"PRAGMA auto_vacuum = INCREMENTAL",		// see CompactJob, only works before the first table
		QString("PRAGMA application_id = %1").arg(ApplicationId),
		QString("PRAGMA user_version = %1").arg(SchemaVersion),
		FolderRecord::getTableDefinition(),
		MediumRecord::tableDefinition(),
		EntryRecord::getTableDefinition(),
		EntryDetail::tableDefinition(),
		ThumbnailRecord::getTableDefinition(),
		Cipher::tableDefinition(),
		// the UNIQUE constraints already index Folder, Entry and Preview by parent
		"CREATE INDEX EntryStatus ON Entry (status) WHERE status <> 0",
		PreviewIndex,
		CoverIndex
	};
	statements << CatalogSettings::tableDefinitions() << EntryMeta::tableDefinition() << FilmRecord::tableDefinitions();

	QSqlQuery query(mHandle);
	bool	  res = prepareConnection(query);
	for(const QString &sql : statements) {
		if(sql.startsWith("CREATE") && !mActiveTransaction) res = res && beginTransaction();
		res = res && query.exec(sql);
		if(!res) {
			mError = query.lastError().text();
			close();
			return false;
		}
	}

	resetSettings();
	mSettings->fillIn();
	const Cipher::Result result = mCipher.create(this, password);
	if((result == Cipher::Ready) && mSettings->save(this) && commit()) return true;
	mError = (result == Cipher::NoMemory) ? tr("There is not enough memory.") : tr("The catalog cannot be written.");
	close();
	return false;
}

Cipher::Result DataBase::changePassword(const QString &from, const QString &to)
{
	if(!beginTransaction()) return Cipher::Broken;

	const Cipher::Result result = mCipher.changePassword(this, from, to);
	if((result == Cipher::Ready) && commit()) return Cipher::Ready;
	rollback();
	return (result == Cipher::Ready) ? Cipher::Broken : result;
}

int DataBase::pragma(const QString &name)
{
	QSqlQuery query(mHandle);

	if(query.exec("PRAGMA " + name) && query.next()) return query.value(0).toInt();
	if(isBusyCode(query.lastError().nativeErrorCode())) mError = tr("The catalog is in use by another program.");
	return -1;
}

void DataBase::close()
{
	if(!isOpen()) return;

	if(mActiveTransaction) rollback();

	mHandle.close();
	mActiveTransaction = false;
	leaveTurn();
}

bool DataBase::execute(const char *sql)
{
	QSqlQuery query(mHandle);

	const bool ok = query.exec(sql);
	mBusy = !ok && isBusyCode(query.lastError().nativeErrorCode());
	return ok;
}

bool DataBase::checkBusy()
{
	return isOpen() && !execute("SELECT count(*) FROM sqlite_master") && mBusy;
}

bool DataBase::beginTransaction()
{
	if(mActiveTransaction)	   return false;
	if(!isOpen())			   return false;
	if(!enterTurn())		   return false;
	if(!execute("BEGIN IMMEDIATE")) {
		leaveTurn();
		return false;
	}

	mActiveTransaction = true;

	return true;
}

bool DataBase::commit()
{
	if(!mActiveTransaction) return false;
	if(!isOpen())			return false;
	if(!execute("COMMIT"))	return false;

	mActiveTransaction = false;
	leaveTurn();

	return true;
}

bool DataBase::rollback()
{
	if(!mActiveTransaction) return false;
	if(!isOpen())			return false;

	// after some errors SQLite has already done it by itself
	mActiveTransaction = false;
	const bool ok = QSqlQuery(mHandle).exec("ROLLBACK");
	leaveTurn();
	return ok;
}

DataBase::Id DataBase::getFolderID(const QString &name, Id parent)
{
	QSqlQuery query = newQuery();
	Id        res   = FolderRecord::TopLevel;

	if(!isOpen()) return FolderRecord::TopLevel;

	FolderRecord::prepareFullSelectQueryByNameAndParent(query, name, parent);
	if(!query.exec()) return FolderRecord::TopLevel;

	if(query.next()) {
		res = query.value(0).toLongLong();
	}
	query.finish();

	return res;
}

DataBase::Id DataBase::resolveFolderPath(const QString &rootname, const QString &path, int roottype, bool addMissing)
{
	QDir			dir(path);
    QStringList		folders = QDir::toNativeSeparators(dir.path()).split(QDir::separator(), Qt::SkipEmptyParts);
	FolderRecord	newRec(this);
	Id				currentId;
	Id				res = FolderRecord::TopLevel;

	currentId = getFolderID(rootname, FolderRecord::TopLevel);
	if(currentId == FolderRecord::TopLevel) {
		if(addMissing) {
			newRec.setName(rootname);
			newRec.setParent(FolderRecord::TopLevel);
			newRec.setType((FolderRecord::Type)roottype);
			if(!newRec.save()) return res;
			currentId = newRec.getId();
		}
	}

	if(!path.isEmpty()) {
		if(currentId != FolderRecord::TopLevel) {
			for(int i = 0; i < folders.size(); ++i) {
				Id id = getFolderID(folders.at(i), currentId);
				if(id == FolderRecord::TopLevel) {
					if(addMissing) {
						newRec.clear();
						newRec.setName(folders.at(i));
						newRec.setParent(currentId);
						newRec.setType(FolderRecord::FR_FOLDER);
						if(!newRec.save()) return res;
						currentId = newRec.getId();
					} else {
						break;
					}
				} else {
					currentId = id;
				}
			}
		}
	}

	res = currentId;

	return res;
}

bool DataBase::folderExists(const QString &name, Id parent)
{
	if(getFolderID(name, parent) == FolderRecord::TopLevel) return false;
	return true;
}

DataBase::Id DataBase::getFirstThumbID(Id entry)
{
	QSqlQuery query = newQuery();
	Id        res   = 0;

	if(!isOpen()) return 0;

	ThumbnailRecord::prepareFullSelectQueryByEntry(query, entry, 1);
	if(!query.exec()) return 0;

	if(query.next()) {
		res = query.value(0).toLongLong();
	}
	query.finish();

	return res;
}
