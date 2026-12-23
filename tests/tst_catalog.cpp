// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "catalogjobs.h"
#include "cdcatimporter.h"
#include "database.h"
#include "entrydetail.h"
#include "entryrecord.h"
#include "scanjob.h"
#include "settingsrecord.h"
#include "testfiles.h"

#include <QCryptographicHash>
#include <QDirIterator>
#include <QTemporaryDir>
#include <QtTest>

class TestCatalog : public QObject
{
	Q_OBJECT

	private slots:
		void init();
		void cleanup();

		void createAndReopen();
		void foreignFiles();
		void settingsOfSecondCatalog();
		void similarFolderNames_data();
		void similarFolderNames();
		void scan();
		void scanRefusesCatalogInside();
		void scanRefusesDuplicateName();
		void cancelAndResume();
		void crashedFiles();
		void refresh();
		void refreshKeepsMissing();
		void refreshCancelled();
		void refreshUnreachable();
		void refreshWrongMedium();
		void remove();
		void removeCancelled();
		void cdCat();
		void cdCatBroken();

	private:
		QTemporaryDir *mDir = nullptr;
		DataBase	  *mDB  = nullptr;
		QString		   mFile;
		QDir		   mSource;

		int count(const QString &sql)
		{
			QSqlQuery query = mDB->newQuery();
			return (query.exec(sql) && query.next()) ? query.value(0).toInt() : -1;
		}
		bool intact()
		{
			QSqlQuery query = mDB->newQuery();
			return query.exec("PRAGMA integrity_check") && query.next() && (query.value(0).toString() == "ok") && (count("SELECT count(*) FROM pragma_foreign_key_check") == 0);
		}
		static Job::Result run(Job &job)
		{
			job.start();
			job.wait();
			return job.result();
		}
		void addPhoto(const QString &name, int number = 0)
		{
			QVERIFY(mSource.mkpath(QFileInfo(name).path()));
			QVERIFY(TestFiles::write(mSource.filePath(name), TestFiles::encoded(TestFiles::picture(400, 300, number), "JPG")));
		}
		DataBase::Id scanSource()
		{
			ScanJob job(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
			return (run(job) == Job::Succeeded) ? job.medium() : 0;
		}
		// name, time and content of everything below the source folder
		QStringList state()
		{
			QStringList	 files;
			QDirIterator it(mSource.path(), QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
			while(it.hasNext()) {
				it.next();
				QFile	   file(it.filePath());
				// asked directly: Windows lists the time of a new folder a little late
				const qint64 modified = QFileInfo(it.filePath()).lastModified().toMSecsSinceEpoch();
				const bool isFile = it.fileInfo().isFile() && file.open(QIODevice::ReadOnly);
				files << it.filePath() + " " + QString::number(modified) + " "
							 + QCryptographicHash::hash(isFile ? file.readAll() : QByteArray(), QCryptographicHash::Sha1).toHex();
			}
			files.sort();
			return files;
		}
};

void TestCatalog::init()
{
	mDir  = new QTemporaryDir;
	mFile = mDir->filePath("a.thumbarium");
	mDB	  = new DataBase;
	QVERIFY(mDB->init());
	mDB->setFile(mFile);
	QVERIFY2(mDB->create(), qPrintable(mDB->errorText()));
	mSource.setPath(mDir->filePath("source"));
	QVERIFY(mSource.mkpath("."));
}

void TestCatalog::cleanup()
{
	QVERIFY(intact());
	delete mDB;
	QVERIFY(!QFile::exists(mFile + "-journal"));
	QVERIFY(!QFile::exists(mFile + "-wal"));
	delete mDir;
}

void TestCatalog::createAndReopen()
{
	mDB->close();
	QVERIFY(mDB->open());
	QCOMPARE(mDB->getSettings()->values().framesPerVideo, 15);
	QCOMPARE(mDB->getSettings()->values().previewSize, 800);
}

void TestCatalog::foreignFiles()
{
	const QString text = mDir->filePath("text.thumbarium");
	QVERIFY(TestFiles::write(text, "not a database"));

	DataBase db;
	QVERIFY(db.init());
	db.setFile(text);
	QVERIFY(!db.open());
	QVERIFY(!db.errorText().isEmpty());

	// a catalog from the future
	count("PRAGMA user_version = 99");
	db.setFile(mFile);
	QVERIFY(!db.open());
}

void TestCatalog::settingsOfSecondCatalog()
{
	mDB->close();
	QVERIFY(mDB->open());
	mDB->close();
	mDB->setFile(mDir->filePath("b.thumbarium"));
	QVERIFY(mDB->create());
	QCOMPARE(count("SELECT count(*) FROM Settings"), 1);
	QVERIFY(QFile::remove(mFile));
}

void TestCatalog::similarFolderNames_data()
{
	QTest::addColumn<QString>("first");
	QTest::addColumn<QString>("second");
	QTest::newRow("underscore") << "Urlaub 2019" << "Urlaub_2019";
	QTest::newRow("percent") << "100 Fotos" << "100%";
	QTest::newRow("umlaut") << QString::fromUtf8("M\xc3\xbcnchen") << "M_nchen";
}

void TestCatalog::similarFolderNames()
{
	QFETCH(QString, first);
	QFETCH(QString, second);

	addPhoto(first + "/a.jpg", 1);
	addPhoto(second + "/a.jpg", 2);
	QVERIFY(scanSource() != 0);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 3);
	QCOMPARE(count("SELECT count(DISTINCT folder) FROM Entry"), 2);
}

void TestCatalog::scan()
{
	addPhoto("Urlaub 2019/a.jpg");
	addPhoto("b.jpg");
	QVERIFY(mSource.mkpath("empty/deeper"));
	QVERIFY(TestFiles::write(mSource.filePath("film.avi"), TestFiles::avi(320, 240, 50, 5)));
	QVERIFY(TestFiles::write(mSource.filePath("readme.txt"), "text"));
	for(const char *name : {"broken.jpg", "broken.mkv", "broken.cr2"}) QVERIFY(TestFiles::write(mSource.filePath(name), "not what the name says"));

	const QStringList before = state();

	ScanJob job(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(job.failedFiles(), 3);
	QCOMPARE(state(), before);

	QCOMPARE(count("SELECT count(*) FROM Folder"), 4);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 7);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 4);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 3 AND length(error) > 0"), 3);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 2 + 2 + 16);
	QCOMPARE(count("SELECT count(*) FROM Medium WHERE scanned > 0"), 1);

	EntryDetail detail;
	QVERIFY(detail.load(mDB, count("SELECT id FROM Entry WHERE filename = 'film.avi'")));
	QCOMPARE(detail.durationMs, 10000);
}

void TestCatalog::scanRefusesCatalogInside()
{
	ScanJob job(mFile, mDir->path(), "CD", FolderRecord::FR_CD);
	QCOMPARE(run(job), Job::Failed);
	QVERIFY(!job.errorText().isEmpty());
	QCOMPARE(count("SELECT count(*) FROM Folder"), 0);
}

void TestCatalog::scanRefusesDuplicateName()
{
	QVERIFY(scanSource() != 0);
	QCOMPARE(scanSource(), 0);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 1);
}

void TestCatalog::cancelAndResume()
{
	for(int i = 0; i < 300; i++) addPhoto(QString("%1.jpg").arg(i), i);

	ScanJob first(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	connect(&first, &Job::progress, &first, [&first](const JobProgress &state) { if(state.count > 0 && state.fraction > 0.0) first.cancel(); }, Qt::DirectConnection);
	QCOMPARE(run(first), Job::Cancelled);

	const int done = count("SELECT count(*) FROM Entry WHERE status = 0");
	QCOMPARE(count("SELECT count(*) FROM Entry"), 300);
	QVERIFY(done > 0);
	QVERIFY(done < 300);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 1"), 300 - done);

	int unfinished = 0;
	ScanJob second(mFile, mSource.path(), first.medium(), [&unfinished](const ScanJob::Summary &summary) {
		unfinished = summary.unfinished;
		return ScanJob::KeepMissing;
	});
	QCOMPARE(run(second), Job::Succeeded);
	QCOMPARE(unfinished, 300 - done);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 300);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 600);
}

void TestCatalog::crashedFiles()
{
	addPhoto("harmless.jpg");
	addPhoto("culprit.jpg");
	const DataBase::Id medium = scanSource();
	count("UPDATE Entry SET status = 2 WHERE filename = 'harmless.jpg'");
	count("UPDATE Entry SET status = 4 WHERE filename = 'culprit.jpg'");

	ScanJob job(mFile, mSource.path(), medium, nullptr);
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(job.failedFiles(), 1);
	QCOMPARE(count("SELECT status FROM Entry WHERE filename = 'harmless.jpg'"), 0);
	QCOMPARE(count("SELECT status FROM Entry WHERE filename = 'culprit.jpg'"), 3);
}

void TestCatalog::refresh()
{
	addPhoto("same.jpg");
	addPhoto("changed.jpg", 1);
	addPhoto("gone.jpg");
	addPhoto("gone folder/deep/x.jpg");
	const DataBase::Id medium = scanSource();
	const int		   same	  = count("SELECT p.id FROM Preview p JOIN Entry e ON e.id = p.entry WHERE e.filename = 'same.jpg'");

	addPhoto("new folder/new.jpg");
	QVERIFY(TestFiles::write(mSource.filePath("changed.jpg"), TestFiles::encoded(TestFiles::picture(900, 100, 2), "JPG")));
	QVERIFY(QFile::remove(mSource.filePath("gone.jpg")));
	QVERIFY(QDir(mSource.filePath("gone folder")).removeRecursively());

	const QStringList before = state();
	ScanJob			 job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::RemoveMissing; });
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(state(), before);
	QCOMPARE(job.summary().added, 1);
	QCOMPARE(job.summary().changed, 1);
	QCOMPARE(job.summary().missing, 2);

	QCOMPARE(count("SELECT count(*) FROM Entry"), 3);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 2);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 6);
	QCOMPARE(count("SELECT d.width FROM Detail d JOIN Entry e ON e.id = d.entry WHERE e.filename = 'changed.jpg'"), 900);
	QCOMPARE(count("SELECT p.id FROM Preview p JOIN Entry e ON e.id = p.entry WHERE e.filename = 'same.jpg'"), same);
}

void TestCatalog::refreshKeepsMissing()
{
	addPhoto("gone.jpg");
	const DataBase::Id medium = scanSource();
	QVERIFY(QFile::remove(mSource.filePath("gone.jpg")));

	ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::KeepMissing; });
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 2);
}

void TestCatalog::refreshCancelled()
{
	addPhoto("gone.jpg");
	const DataBase::Id medium = scanSource();
	QVERIFY(QFile::remove(mSource.filePath("gone.jpg")));
	addPhoto("new.jpg");

	ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::Cancel; });
	QCOMPARE(run(job), Job::Cancelled);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE filename = 'gone.jpg'"), 1);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 1);
}

void TestCatalog::refreshUnreachable()
{
	addPhoto("a.jpg");
	const DataBase::Id medium = scanSource();
	QVERIFY(QDir(mSource.path()).removeRecursively());

	ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::RemoveMissing; });
	QCOMPARE(run(job), Job::Failed);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 2);

	MediumRecord record;
	QVERIFY(record.load(mDB, medium));
	QCOMPARE(record.locate(), QString());
}

void TestCatalog::refreshWrongMedium()
{
	addPhoto("a.jpg");
	const DataBase::Id medium = scanSource();

	MediumRecord record;
	QVERIFY(record.load(mDB, medium));
	QCOMPARE(record.locate(), QDir(mSource.canonicalPath()).path());

	// the same path, but another disc in the drive
	count("UPDATE Medium SET serial = replace(replace(serial, '0', 'X'), substr(serial, 1, 1), 'Y'), label = 'other', size = 1");
	QVERIFY(QFile::remove(mSource.filePath("a.jpg")));
	const ScanJob::ConfirmFunction removeAll = [](const ScanJob::Summary &) { return ScanJob::RemoveMissing; };
	ScanJob refused(mFile, mSource.path(), medium, removeAll);
	QCOMPARE(run(refused), Job::Failed);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 1);

	ScanJob allowed(mFile, mSource.path(), medium, removeAll);
	allowed.setAnyVolume(true);
	QCOMPARE(run(allowed), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 0);
}

void TestCatalog::remove()
{
	for(int i = 0; i < 100; i++) addPhoto(QString("%1/a.jpg").arg(i), i);
	const DataBase::Id medium = scanSource();
	const qint64	   size	  = QFileInfo(mFile).size();
	const QStringList  before = state();

	RemoveJob job(mFile, medium);
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(state(), before);
	for(const char *table : {"Folder", "Entry", "Preview", "Detail", "Medium"}) QCOMPARE(count(QString("SELECT count(*) FROM %1").arg(table)), 0);
	QVERIFY(QFileInfo(mFile).size() < size / 4);
}

void TestCatalog::removeCancelled()
{
	for(int i = 0; i < 5; i++) addPhoto(QString("%1/a.jpg").arg(i), i);
	const DataBase::Id medium = scanSource();

	RemoveJob job(mFile, medium);
	connect(&job, &Job::progress, &job, [&job](const JobProgress &) { job.cancel(); }, Qt::DirectConnection);
	QCOMPARE(run(job), Job::Cancelled);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 5);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 10);
}

void TestCatalog::cdCat()
{
	const QString file = mDir->filePath("cdcat.xml");
	QVERIFY(TestFiles::write(file, "<catalog><media name=\"M\" type=\"CD\"><directory name=\"d\">"
							 "<file name=\"a\" size=\"123 byte\"/><file name=\"b\" size=\"456\"/>"
							 "<file name=\"c\" size=\"1.50 Kb\"/><file name=\"d.jpg\" size=\"1,50 Kb\"/>"
							 "</directory></media><media name=\"M\" type=\"DVD\"/></catalog>"));

	CdCatImporter importer(mFile, file);
	QVERIFY2(run(importer) == Job::Succeeded, qPrintable(importer.errorText()));
	QCOMPARE(count("SELECT count(*) FROM Folder WHERE parent IS NULL"), 2);
	QCOMPARE(count("SELECT filesize FROM Entry WHERE filename = 'a'"), 123);
	QCOMPARE(count("SELECT filesize FROM Entry WHERE filename = 'b'"), 456);
	QCOMPARE(count("SELECT filesize FROM Entry WHERE filename = 'c'"), 1500);
	QCOMPARE(count("SELECT filesize FROM Entry WHERE filename = 'd.jpg'"), 1500);
}

void TestCatalog::cdCatBroken()
{
	const QString file = mDir->filePath("cdcat.xml");
	QVERIFY(TestFiles::write(file, "<catalog><media name=\"M\" type=\"CD\"><directory name=\"d\"><file name=\"a\" size=\"1 b\"/>"));

	CdCatImporter importer(mFile, file);
	QCOMPARE(run(importer), Job::Failed);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 0);
}

QTEST_MAIN(TestCatalog)
#include "tst_catalog.moc"
