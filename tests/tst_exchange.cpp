// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger
//
// Every system must read and write the catalogs of the others. In data/exchange are some
// that were made on Windows and on macOS, and some that both have written to. Once they
// are there they are never replaced: later versions have to read them as well.
//
// THUMBARIUM_SAMPLES=make tst_exchange    makes those of this system that are missing

#include <QtTest>

#include <atomic>

#include <QDirIterator>
#include <QTemporaryDir>

#include "catalogsettings.h"
#include "catalogjobs.h"
#include "database.h"
#include "entrydetail.h"
#include "folderrecord.h"
#include "mediumrecord.h"
#include "testfiles.h"

#if defined(Q_OS_WIN)
static const QString System = "windows";
#elif defined(Q_OS_MACOS)
static const QString System = "macos";
#else
static const QString System = "linux";
#endif

// Composed here. On a Mac it may be typed as letters with separate dots.
static const QString Password = QString::fromUtf8("Gr\u00fc\u00dfe \u00c4pfel \u20ac 42");
static const QString Medium	  = QString::fromUtf8("M\u00fcllers Festplatte");
static const QString Path	  = QString::fromUtf8("Stra\u00dfe/\u65e5\u672c \U0001f600");
static const int	 Files	  = 300;

static QString nameOf(int i)
{
	return QString::fromUtf8("Gr\u00fc\u00dfe vom Meer %1.jpg").arg(i, 4, 10, QChar('0'));
}

// larger than a page, and never the same
static QByteArray pictureOf(int i)
{
	QByteArray data(500 + i * 137 % 40000, Qt::Uninitialized);
	quint32	   state = static_cast<quint32>(i) + 1;

	for(char &byte : data) {
		state = state * 1664525u + 1013904223u;
		byte  = static_cast<char>(state >> 24);
	}
	return data;
}

class TestExchange : public QObject
{
	Q_OBJECT

	private slots:
		void initTestCase();
		void library();
		void nothingReadable();
		void wrongPassword();
		void damaged();
		void newOnes_data();
		void newOnes();
		void converted_data() { newOnes_data(); }
		void converted();
		void convertingStopped();
		void passwordInPlace();
		void changedMeanwhile();
		void samples_data();
		void samples();

	private:
		QTemporaryDir mDir;

		static QString kinds(int i) { return QStringList{"open", "content", "whole"}.at(i); }
		static bool isLocked(const QString &file) { return !file.contains("open"); }
		static bool make(const QString &file, const QString &kind);
		static bool add(DataBase &db, const QString &system);
		static void check(const QString &file, const QStringList &systems, const QString &password = Password);
		static QByteArray contentOf(const QString &name)
		{
			QFile file(name);
			return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
		}
		static QVariant value(DataBase &db, const QString &sql)
		{
			QSqlQuery query = db.newQuery();
			return (query.exec(sql) && query.next()) ? query.value(0) : QVariant();
		}
};

// What a system leaves in a catalog of its own, and in those of the others
bool TestExchange::add(DataBase &db, const QString &system)
{
	QSqlQuery query = db.newQuery();
	const DataBase::Id folder = db.resolveFolderPath(Medium, Path + "/" + system, FolderRecord::FR_HDD, true);

	if((folder <= 0) || !db.beginTransaction()) return false;
	for(int i = 0; i < Files; i++) {
		query.prepare("INSERT INTO Entry (filename, folder, generictype, filesize, mtime, status) VALUES (?, ?, 1, ?, ?, 0)");
		query.addBindValue(nameOf(i));
		query.addBindValue(folder);
		query.addBindValue(5000000000LL + i);
		query.addBindValue(1700000000000LL + i);
		if(!query.exec()) return false;
		if(i % 10 != 0) continue;
		const DataBase::Id entry = query.lastInsertId().toLongLong();
		query.prepare("INSERT INTO Preview (entry, kind, position, timems, width, height, image) VALUES (?, 0, 0, 0, 320, 200, ?)");
		query.addBindValue(entry);
		query.addBindValue(db.cipher().seal(pictureOf(i), "sample"));
		if(!query.exec()) return false;
	}
	return db.commit();
}

bool TestExchange::make(const QString &file, const QString &kind)
{
	DataBase   db;
	const auto forgotten = qScopeGuard([&db] { db.forgetPassword(); });		// or it could be opened without

	db.setFile(file);
	return db.init() && db.create((kind == "open") ? QString() : Password, (kind == "whole") ? DataBase::WholeFile : DataBase::Content)
		   && TestFiles::selectTypes(db) && add(db, System);
}

void TestExchange::check(const QString &file, const QStringList &systems, const QString &password)
{
	DataBase db;

	db.setFile(file);
	QVERIFY(db.init());
	if(isLocked(file)) {
		QVERIFY(!db.open());
		QVERIFY2(db.needsPassword(), qPrintable(db.errorText()));
	}
	QVERIFY2(db.open(isLocked(file) ? password : QString()), qPrintable(db.errorText()));
	const auto forgotten = qScopeGuard([&db] { db.forgetPassword(); });

	QCOMPARE(value(db, "PRAGMA integrity_check").toString(), QString("ok"));
	QCOMPARE(value(db, "PRAGMA page_size").toInt(), DataBase::PageSize);
	QCOMPARE(value(db, "SELECT count(*) FROM Entry").toLongLong(), systems.size() * Files);
	QCOMPARE(value(db, "SELECT count(*) FROM Folder WHERE parent IS NULL").toInt(), 1);
	for(const QString &system : systems) {
		const DataBase::Id folder = db.resolveFolderPath(Medium, Path + "/" + system, FolderRecord::FR_HDD);
		QVERIFY2(folder > 0, qPrintable(system));
		QSqlQuery query = db.newQuery();
		query.prepare("SELECT e.filename, e.filesize, e.mtime, p.image FROM Entry e LEFT JOIN Preview p ON p.entry = e.id WHERE e.folder = ? ORDER BY e.filename");
		query.addBindValue(folder);
		QVERIFY(query.exec());
		int i = 0;
		for(; query.next(); i++) {
			QCOMPARE(query.value(0).toString(), nameOf(i));
			QCOMPARE(query.value(1).toLongLong(), 5000000000LL + i);
			QCOMPARE(query.value(2).toLongLong(), 1700000000000LL + i);
			if(i % 10 == 0) QVERIFY(db.cipher().open(query.value(3).toByteArray(), "sample") == pictureOf(i));
		}
		QCOMPARE(i, Files);
	}
}

void TestExchange::initTestCase()
{
	QVERIFY(mDir.isValid());
}

// The one of this program, not one of Qt or of the system
void TestExchange::library()
{
	const QString file = mDir.filePath("library-open.thumbarium");
	QVERIFY(make(file, "open"));
	DataBase db;
	db.setFile(file);
	QVERIFY(db.init() && db.open());
	QCOMPARE(value(db, "SELECT sqlite_version()").toString(), QString("3.54.1"));
	QCOMPARE(value(db, "SELECT sqlite3mc_version()").toString().section(' ', -1), QString("2.8.0"));
	QVERIFY(!value(db, "SELECT writefile('x', 'x')").isValid());		// a catalog must not reach other files
	QVERIFY(!value(db, "SELECT readfile('x')").isValid());
}

void TestExchange::nothingReadable()
{
	const QString open = mDir.filePath("names-open.thumbarium"), whole = mDir.filePath("names-whole.thumbarium");
	QVERIFY(make(open, "open") && make(whole, "whole"));
	QVERIFY(!DataBase::isWhollyEncrypted(open));
	QVERIFY(DataBase::isWhollyEncrypted(whole));

	const QList<QByteArray> words = {"vom Meer", "Festplatte", "CREATE TABLE", "filename", "SQLite", QString::fromUtf8("Gr\u00fc\u00dfe").toUtf8(), pictureOf(10).left(16)};
	for(const QByteArray &word : words) {
		QVERIFY2(contentOf(open).contains(word), word);		// or this test would find nothing at all
		QVERIFY2(!contentOf(whole).contains(word), word);
	}

	// nor while something is written
	DataBase db;
	db.setFile(whole);
	QVERIFY(db.init() && db.open(Password));
	QCOMPARE(value(db, "PRAGMA temp_store").toInt(), 2);
	QVERIFY(db.beginTransaction());
	QVERIFY(db.newQuery().exec("PRAGMA cache_size = 5") && db.newQuery().exec("PRAGMA cache_spill = ON"));
	QVERIFY(db.newQuery().exec("UPDATE Entry SET filename = filename || 'x'"));
	const QByteArray journal = contentOf(whole + "-journal");
	QVERIFY(journal.size() > DataBase::PageSize);
	for(const QByteArray &word : words) QVERIFY2(!journal.contains(word), word);
	QVERIFY(db.rollback());
	db.close();
	db.forgetPassword();
	check(whole, {System});
}

void TestExchange::wrongPassword()
{
	const QString file = mDir.filePath("password-whole.thumbarium");
	QVERIFY(make(file, "whole"));
	{
		DataBase known;		// jobs open it without, once somebody has typed it
		known.setFile(file);
		QVERIFY(known.init() && known.open(Password));
		DataBase job;
		job.setFile(file);
		QVERIFY(job.init() && job.open());
		QVERIFY(known.revive());
		known.forgetPassword();
	}
	DataBase db;
	db.setFile(file);
	QVERIFY(db.init());
	for(const QString &password : {QString(), QString("wrong password"), Password + ' ', Password.toLower()}) {
		QVERIFY(!db.open(password));
		QVERIFY(db.needsPassword());
		QVERIFY(!db.isOpen());
	}
	// as it may be typed on another system
	check(file, {System}, Password.normalized(QString::NormalizationForm_D));
	check(file, {System}, Password.normalized(QString::NormalizationForm_C));
}

void TestExchange::damaged()
{
	const QString file = mDir.filePath("damaged-whole.thumbarium");
	QVERIFY(make(file, "whole"));
	{
		QFile raw(file);
		QVERIFY(raw.open(QIODevice::ReadWrite) && raw.seek(raw.size() / 2));
		const char byte = raw.peek(1).at(0);
		QCOMPARE(raw.write(QByteArray(1, static_cast<char>(byte ^ 1))), 1);
	}
	DataBase db;
	db.setFile(file);
	QVERIFY(db.init());
	QVERIFY(!db.open(Password) || (value(db, "PRAGMA integrity_check").toString() != "ok"));
	db.forgetPassword();
}

void TestExchange::newOnes_data()
{
	QTest::addColumn<QString>("kind");
	for(int i = 0; i < 3; i++) QTest::newRow(qPrintable(kinds(i))) << kinds(i);
}

void TestExchange::newOnes()
{
	QFETCH(QString, kind);
	const QString file = mDir.filePath("new-" + kind + ".thumbarium");
	QVERIFY(make(file, kind));
	check(file, {System});
}

// In the place of the old file, and nobody else can write while it is copied
void TestExchange::passwordInPlace()
{
	const QString file = mDir.filePath("place-whole.thumbarium"), another = "another password";
	QVERIFY(make(file, "whole"));
	EncryptJob		job(file, file, Password, another);
	std::atomic<bool> tried{false}, wrote{false};
	connect(&job, &Job::progress, &job, [&](const JobProgress &progress) {
		if(tried || (progress.fraction < 0.0)) return;		// before the copy
		tried = true;
		DataBase other;
		other.setPatience(100);
		other.setFile(file);
		wrote = other.init() && other.open(Password) && other.beginTransaction();
	}, Qt::DirectConnection);
	job.start();
	QVERIFY(job.wait(60000));
	QVERIFY2(job.result() == Job::Succeeded, qPrintable(job.errorText()));
	QVERIFY(!wrote);
	DataBase::forgetPassword(file);
	check(file, {System}, another);
	QCOMPARE(QDir(mDir.path()).entryList({"*.new", "*.old", "place*-journal"}).size(), 0);

	EncryptJob wrong(file, file, "not this one", Password);
	wrong.start();
	QVERIFY(wrong.wait(60000));
	QCOMPARE(wrong.result(), Job::Failed);
	DataBase::forgetPassword(file);
	check(file, {System}, another);

	EncryptJob stopped(file, file, another, Password);
	stopped.cancel();
	stopped.start();
	QVERIFY(stopped.wait(60000));
	QCOMPARE(stopped.result(), Job::Cancelled);
	DataBase::forgetPassword(file);
	check(file, {System}, another);
	QCOMPARE(QDir(mDir.path()).entryList({"*.new"}).size(), 0);
}

// The last moment before the files are exchanged
void TestExchange::changedMeanwhile()
{
	const QString old = mDir.filePath("old.bin"), fresh = mDir.filePath("fresh.bin");
	QString		  error;
	int			  asked = 0;
	QVERIFY(TestFiles::write(old, "old") && TestFiles::write(fresh, "fresh") && TestFiles::write(old + "-journal", "somebody writes"));
	QVERIFY(!DataBase::exchange(fresh, old, true, [&] {
		if(++asked == 2) TestFiles::write(old, "changed by somebody");
		return true;
	}, error));
	QVERIFY(!error.isEmpty());
	QCOMPARE(contentOf(old), QByteArray("changed by somebody"));
	QVERIFY(QFile::remove(old + "-journal"));
	QVERIFY(!DataBase::exchange(fresh, old, false, [] { return true; }, error));		// is not to be replaced
	QVERIFY(DataBase::exchange(fresh, old, true, [] { return true; }, error));
	QCOMPARE(contentOf(old), QByteArray("fresh"));
	QVERIFY(!QFile::exists(fresh));
}

// Into a wholly encrypted one, from each kind
void TestExchange::converted()
{
	QFETCH(QString, kind);
	const QString file = mDir.filePath("before-" + kind + ".thumbarium");
	// characters that mean something in a URI
	const QString target = mDir.filePath(QString::fromUtf8("nachher 100% #1 & 'ja' \u00fc-whole.thumbarium"));
	const QString another = "another password";
	QFile::remove(target);
	QVERIFY(make(file, kind));
	DataBase db;
	db.setFile(file);
	QVERIFY(db.init() && db.open((kind == "open") ? QString() : Password));
	double last = 0.0;
	QVERIFY2(db.writeEncrypted(target, Password, another, [&last](double fraction) { last = fraction; return true; }), qPrintable(db.errorText()));
	QVERIFY(last <= 1.0);
	db.forgetPassword();
	db.close();
	{
		DataBase known;
		known.setFile(target);
		QVERIFY(known.init() && known.open(another));
		known.forgetPassword();
	}
	QVERIFY(DataBase::isWhollyEncrypted(target));
	check(target, {System}, another);
	check(file, {System});			// is still what it was
	DataBase old;
	old.setFile(target);
	QVERIFY(old.init() && !old.open(Password));
}

void TestExchange::convertingStopped()
{
	const QString file = mDir.filePath("stopped-open.thumbarium"), target = mDir.filePath("stopped-whole.thumbarium");
	QVERIFY(make(file, "open"));
	DataBase db;
	db.setFile(file);
	QVERIFY(db.init() && db.open());
	QVERIFY(db.beginTransaction());
	QSqlQuery query = db.newQuery();		// enough that somebody can stop it
	QVERIFY(query.exec("WITH RECURSIVE n (i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 6000) INSERT INTO Preview (entry, kind, position, image) SELECT 1, 5, i, randomblob(60000) FROM n"));
	QVERIFY(db.commit());
	QVERIFY(!db.writeEncrypted(target, QString(), Password, [](double) { return false; }));
	QVERIFY(!QFile::exists(target) && !QFile::exists(target + "-journal"));
	QVERIFY(QFile::exists(file) && db.newQuery().exec("SELECT count(*) FROM Entry"));

	QVERIFY(TestFiles::write(target, "somebody else's"));
	QVERIFY(!db.writeEncrypted(target, QString(), Password, [](double) { return true; }));
	QCOMPARE(contentOf(target), QByteArray("somebody else's"));
}

// windows-whole.thumbarium, windows-macos-whole.thumbarium: who has written to it, in this order
void TestExchange::samples_data()
{
	QTest::addColumn<QString>("name");
	QDir folder(SAMPLES);

	if(qEnvironmentVariable("THUMBARIUM_SAMPLES") == "make") {
		QVERIFY(folder.mkpath("."));
		const QStringList before = folder.entryList({"*.thumbarium"}, QDir::Files, QDir::Name);
		for(int i = 0; i < 3; i++) {
			const QString file = folder.filePath(System + "-" + kinds(i) + ".thumbarium");
			if(!QFile::exists(file)) QVERIFY(make(file, kinds(i)));
		}
		for(const QString &name : before) {
			QStringList	  parts = QFileInfo(name).completeBaseName().split('-');
			const QString kind	= parts.takeLast();
			if(parts.contains(System) || (parts.size() > 1)) continue;
			const QString file = folder.filePath((parts << System << kind).join('-') + ".thumbarium");
			if(QFile::exists(file)) continue;
			QVERIFY(QFile::copy(folder.filePath(name), file));
			DataBase db;
			db.setFile(file);
			QVERIFY(db.init() && db.open(isLocked(file) ? Password : QString()) && add(db, System));
			db.forgetPassword();
		}
	}
	const QStringList names = folder.entryList({"*.thumbarium"}, QDir::Files, QDir::Name);
	QVERIFY2(names.contains("windows-whole.thumbarium"), "no samples");
	for(const QString &name : names) QTest::newRow(qPrintable(name)) << name;
}

void TestExchange::samples()
{
	QFETCH(QString, name);
	const QString file = mDir.filePath("copy-" + name);		// the original stays as it is
	QVERIFY(QFile::copy(QString(SAMPLES) + "/" + name, file));
	QVERIFY(QFile::setPermissions(file, QFile::ReadOwner | QFile::WriteOwner));
	QStringList systems = QFileInfo(name).completeBaseName().split('-');
	QCOMPARE(DataBase::isWhollyEncrypted(file), systems.takeLast() == "whole");

	check(file, systems);
	if(QTest::currentTestFailed()) return;

	// and this system writes to it
	{
		DataBase db;
		db.setFile(file);
		QVERIFY(db.init() && db.open(isLocked(file) ? Password : QString()));
		QVERIFY(add(db, "again"));
		QVERIFY(db.newQuery().exec("VACUUM"));
		db.forgetPassword();
	}
	check(file, systems << "again");
}

QTEST_GUILESS_MAIN(TestExchange)
#include "tst_exchange.moc"
