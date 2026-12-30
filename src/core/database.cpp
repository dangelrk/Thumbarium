// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "database.h"

#include <QDeadlineTimer>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QWaitCondition>
#include <QDebug>

#include <QScopeGuard>
#include <QDateTime>
#include <QElapsedTimer>
#include <QMap>
#include <QSemaphore>
#include <QSqlDriver>
#include <QThread>
#include <QUrl>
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
#include "sqlitedriver.h"
#include "thumbnailrecord.h"

#include <filesystem>
#include <system_error>
#include <thread>

#ifdef Q_OS_WIN
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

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
	mHandle = QSqlDatabase::addDatabase(newSqliteDriver(), mConnName);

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

// The first bytes of a wholly encrypted catalog: the salt, then what SQLite writes about
// its pages. That part is always readable. 32 bytes of each page belong to the cipher.
static const int HeadSize = 24;

static QByteArray saltFrom(const QByteArray &head)
{
	if((head.size() != HeadSize) || head.startsWith("SQLite format 3")) return QByteArray();
	const QByteArray pages = head.mid(16);
	const char		 usual[] = {1, 1, 32, 64, 32, 32};
	const int		 size	 = (static_cast<uchar>(pages.at(0)) << 8) | static_cast<uchar>(pages.at(1));		// 1: 65536
	const bool		 fits	 = (size == 1) || ((size >= 512) && ((size & (size - 1)) == 0));
	return (fits && (pages.mid(2) == QByteArray(usual, sizeof(usual)))) ? head.first(Cipher::SaltSize) : QByteArray();
}

// Only for files that nobody in this program has open, see headOfSqlite()
static QByteArray saltOf(const QString &fileName)
{
	QFile file(fileName);

	return file.open(QIODevice::ReadOnly) ? saltFrom(file.read(HeadSize)) : QByteArray();
}

bool DataBase::isWhollyEncrypted(const QString &fileName)
{
	return !saltOf(fileName).isEmpty();
}

static QByteArray rawKey(const QByteArray &key, const QByteArray &salt)
{
	return "raw:hex:" + key.toHex() + salt.toHex();
}

// Before anything else is asked. All of it is said, even if it is the default: that may
// change with a later version, and every system has to do the same.
bool DataBase::unlock(const QByteArray &key)
{
	QSqlQuery  query(mHandle);
	QByteArray command = "PRAGMA key = '" + rawKey(key, mSalt) + "'";
	const bool ok	   = query.exec("PRAGMA cipher = 'chacha20'") && query.exec("PRAGMA legacy = 0") && query.exec("PRAGMA plaintext_header_size = 0")
						 && query.exec(QString::fromLatin1(command))
						 && query.exec("PRAGMA temp_store = MEMORY");		// or names would be in a file for a while

	Cipher::wipe(command);
	return ok;
}

QByteArray DataBase::settingsKey() const
{
	QByteArray key;

	if(mSalt.isEmpty() || (Cipher::fileKey(mSalt, QString(), key) != Cipher::Ready)) return QByteArray();
	const QByteArray result = Cipher::derive(key, "program settings");
	Cipher::wipe(key);
	return result;
}

void DataBase::forgetPassword()
{
	if(!mSalt.isEmpty()) Cipher::forgetFile(mSalt);
	Cipher::forget(mCipher.catalog());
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

	mSalt = saltFrom(headOfSqlite(mHandle.driver(), HeadSize));
	QByteArray key;
	const auto wiped = qScopeGuard([&key] { Cipher::wipe(key); });
	if(!mSalt.isEmpty()) {
		const Cipher::Result result = Cipher::fileKey(mSalt, password, key);
		mNeedsPassword = (result == Cipher::PasswordNeeded);
		if(mNeedsPassword)						 mError = tr("The catalog is protected with a password.");
		else if(result == Cipher::NoMemory)		 mError = tr("There is not enough memory.");
		else if((result != Cipher::Ready) || !unlock(key)) mError = tr("The catalog is damaged.");
		if(!mError.isEmpty()) {
			close();
			return false;
		}
	}

	// All in one go: with the first look nobody can lock it any more until the end. In
	// between, a busy catalog would seem to be a damaged one.
	QSqlQuery(mHandle).exec("BEGIN");
	const int application = pragma("application_id");
	mBusy = false;
	if((application < 0) && !mError.isEmpty()) {
		mBusy = true;		// nobody knows what it is
	} else if((application < 0) && !mSalt.isEmpty()) {
		QSqlQuery look(mHandle);
		mNeedsPassword = !look.exec("PRAGMA application_id") && ((look.lastError().nativeErrorCode().toInt() & 0xff) == 26);		// SQLITE_NOTADB
		mError		   = mNeedsPassword ? tr("The password is wrong.") : tr("The catalog cannot be read.") + ' ' + look.lastError().text();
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
			const bool films = FilmRecord::hasTables(this);
			if(query.exec("COMMIT") && prepareConnection(query) && (films || FilmRecord::addTables(this))) {
				if(!mSalt.isEmpty()) Cipher::rememberFile(mSalt, key);
				return true;
			}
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

bool DataBase::create(const QString &password, Protection protection)
{
	mError.clear();
	mNeedsPassword = false;

	if(!isValid() || mFileName.isEmpty()) return false;

	// An existing catalog is only replaced once the new one is complete
	const QString target = mFileName;
	mFileName = QFileInfo(target).absoluteDir().filePath(QUuid::createUuid().toString(QUuid::Id128).left(8) + ".new");		// short, the path may be long
	const bool	  made = createTables(password, protection);
	const QString temporary = mFileName;
	close();
	mFileName = target;

	if(made && replaceBy(temporary) && open()) return true;		// the key is known by now

	forgetPassword();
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

bool DataBase::exchange(const QString &written, const QString &target, bool replace, const std::function<bool()> &wanted, QString &error)
{
	const QFileInfo before(target);
	const bool		existed = before.exists();
	const qint64	size	= before.size();
	const QDateTime time	= before.lastModified();

#ifndef Q_OS_WIN
	if(existed) QFile::setPermissions(written, before.permissions());
#endif
	// Somebody may still have it open for a moment, above all on Windows
	for(int i = 0; i < 100; i++) {
		if(i > 0) QThread::msleep(200);
		if(!wanted()) {
			error.clear();
			return false;
		}
		const QFileInfo now(target);
		if(now.exists() && !replace) {
			error = tr("There is another file of this name by now.");
			return false;
		}
		if((now.exists() != existed) || (existed && ((now.size() != size) || (now.lastModified() != time)))) {
			error = tr("Another program has changed the catalog meanwhile. It was left as it is.");
			return false;
		}
		// in one step: there is never a moment without a catalog. A journal means that somebody is writing.
		if(!(existed && !now.isWritable()) && !QFile::exists(target + "-journal") && renameFile(written, target)) return true;
	}
	error = tr("The existing file cannot be replaced. Is it open somewhere else?");
	return false;
}

void DataBase::forgetPassword(const QString &fileName)
{
	const QByteArray salt = saltOf(fileName);

	if(!salt.isEmpty()) Cipher::forgetFile(salt);
}

// All that was written is on the disk, not only on its way
static bool syncFile(const QString &fileName)
{
	QFile file(fileName);

	if(!file.open(QIODevice::ReadWrite)) return false;
#if defined(Q_OS_WIN)
	return _commit(file.handle()) == 0;
#elif defined(Q_OS_MACOS)
	return (fcntl(file.handle(), F_FULLFSYNC) == 0) || (fsync(file.handle()) == 0);		// not every file system can do the first
#else
	return fsync(file.handle()) == 0;
#endif
}

// How many rows each table has
static bool countRows(QSqlQuery query, QMap<QString, qint64> &rows)
{
	QStringList tables;

	if(!query.exec("SELECT name FROM sqlite_master WHERE type = 'table' AND name NOT LIKE 'sqlite_%'")) return false;
	while(query.next()) tables << query.value(0).toString();
	for(const QString &table : std::as_const(tables)) {
		if(!query.exec("SELECT count(*) FROM \"" + table + "\"") || !query.next()) return false;
		rows.insert(table, query.value(0).toLongLong());
	}
	return !tables.isEmpty();
}

// Runs a statement that takes long. Meanwhile "look" is asked now and then, in another
// thread; false stops the statement.
static bool runWatched(QSqlQuery &query, const QSqlDriver *driver, const QString &sql, const std::function<bool()> &look)
{
	QSemaphore	done;
	std::thread watcher([&] {
		bool wanted = true;
		while(!done.tryAcquire(1, 200)) {
			wanted = wanted && look();
			if(!wanted) interruptSqlite(driver);
		}
	});
	const bool ok = query.exec(sql);

	done.release();
	watcher.join();
	return ok;
}

bool DataBase::writeEncrypted(const QString &fileName, const QString &password, const QString &newPassword, const std::function<bool(double)> &progress)
{
	const QByteArray salt = Cipher::newSalt();
	QByteArray		 key;

	mError.clear();
	if(!isOpen() || newPassword.isEmpty() || QFile::exists(fileName)) return false;
	if(Cipher::fileKey(salt, newPassword, key) != Cipher::Ready) {
		mError = tr("There is not enough memory.");
		return false;
	}

	bool	   ok	 = false;
	const auto clean = qScopeGuard([&] {
		Cipher::wipe(key);
		if(ok) return;
		Cipher::forgetFile(salt);
		QFile::remove(fileName);
		QFile::remove(fileName + "-journal");
	});

	QMap<QString, qint64> before, after;
	const qint64		  size = qMax<qint64>(1, static_cast<qint64>(pragma("page_count")) * pragma("page_size"));
	const QString		  written = tr("The new file cannot be written.");
	bool				  wanted  = true;
	const auto			  ask	  = [&](double fraction) {
		wanted = wanted && progress(fraction);
		return wanted;
	};
	{
		// Copying is most of the work, comparing the rest
		const QByteArray path = QUrl::toPercentEncoding(QDir::fromNativeSeparators(fileName), "/:");
		QString			 sql  = "VACUUM INTO 'file:" + QString::fromLatin1(path.startsWith('/') ? (path.startsWith("//") ? "//" + path : path) : "///" + path).replace('\'', "%27")
						+ "?cipher=chacha20&legacy=0&plaintext_header_size=0&key=" + QString::fromLatin1(rawKey(key, salt)) + "'";
		QSqlQuery query(mHandle);
		if(!countRows(QSqlQuery(mHandle), before)) {
			mError = tr("The catalog is damaged.");
			return false;
		}
		const bool copied = runWatched(query, mHandle.driver(), sql, [&] { return ask(0.7 * qMin(1.0, static_cast<double>(QFileInfo(fileName).size()) / size)); });
		query.clear();		// or it would share the text
		sql.fill('0');
		if(!copied || !wanted) {
			mError = written;
			return false;
		}
	}

	// the new one as anybody would open it
	Cipher::rememberFile(salt, key);
	DataBase copy;
	copy.setFile(fileName);
	if((saltOf(fileName) != salt) || !copy.init() || !copy.open()) {
		mError = written;
		return false;
	}
	// this part has a password of its own, it has to be the same
	if(copy.mCipher.isActive() && (copy.changePassword(password, newPassword) != Cipher::Ready)) {
		mError = written;
		return false;
	}
	QElapsedTimer timer;
	timer.start();
	QSqlQuery  query(copy.mHandle);
	const bool checked = countRows(QSqlQuery(copy.mHandle), after) && runWatched(query, copy.mHandle.driver(), "PRAGMA quick_check(1)", [&] {
		return ask(1.0 - 0.3 / (1.0 + timer.elapsed() / 10000.0));		// nobody knows how long it takes
	});
	if(!wanted || !checked || !query.next() || (query.value(0).toString() != "ok") || (before != after)) {
		mError = tr("The new file is not the same as the catalog. Has another program changed it?");
		query.clear();
		return false;
	}
	query.clear();
	copy.close();
	ok = syncFile(fileName);
	if(!ok) mError = written;
	return ok;
}

bool DataBase::createTables(const QString &password, Protection protection)
{
	const bool whole = (protection == WholeFile) && !password.isEmpty();

	mHandle.setDatabaseName(mFileName);
	mHandle.setConnectOptions(QString("QSQLITE_BUSY_TIMEOUT=%1").arg(mPatience));
	if(!mHandle.open()) {
		mError = mHandle.lastError().text();
		return false;
	}

	mSalt.clear();
	if(whole) {
		QByteArray key;
		mSalt = Cipher::newSalt();
		const Cipher::Result made = Cipher::fileKey(mSalt, password, key);
		const bool			 ok	  = (made == Cipher::Ready) && unlock(key);
		if(ok) Cipher::rememberFile(mSalt, key);
		Cipher::wipe(key);
		if(!ok) {
			mError = (made == Cipher::NoMemory) ? tr("There is not enough memory.") : tr("The catalog cannot be written.");
			close();
			return false;
		}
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
	const Cipher::Result result = mCipher.create(this, whole ? QString() : password);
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
