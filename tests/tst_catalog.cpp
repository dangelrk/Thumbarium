// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "copycheck.h"
#include "catalogjobs.h"
#include "catalogreader.h"
#include "catalogsettings.h"
#include "cdcatimporter.h"
#include "database.h"
#include "entrydetail.h"
#include "entrymeta.h"
#include "entryrecord.h"
#include "filmrecord.h"
#include "drive.h"
#include "folderlisting.h"
#include "originalfile.h"
#include "originaljob.h"
#include "scanjob.h"
#include "cipher.h"
#include "testfiles.h"
#include "thumbnailrecord.h"

#include <QCryptographicHash>
#include <QDirIterator>
#include <QProcess>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QUuid>
#include <QStorageInfo>
#include <QtEndian>
#include <QtTest>

#include <atomic>
#include <memory>

#include <thread>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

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
		void albumCover();
		void smallPhotosFromBefore();
		void renamedFolder();
		void renamedTooLate();
		void renamedUnfinished();
		void pace();
		void paceOfScan();
		void driveKinds_data();
		void driveKinds();
		void filmRecords();
		void copiesThatStay();
		void olderCatalog();
		void settingsByType();
		void otherSettings();
		void smallerPictures_data();
		void smallerPictures();
		void nothingByDefault();
		void fileNames();
		void neverReplaces();
		void renameOriginal();
		void copyOriginals();
		void deleteOriginals();
		void trashOriginal();
		void onlyTheRightOriginal();
		void markOfMedium();
		void markInScan();
		void networkDrive();
		void otherDiskAtShare();
		void markAndUserFile();
#ifdef Q_OS_WIN
		void dotAtTheEnd();
		void spaceAtTheEnd();
		void fileInUse();
#endif
		void editedFrames();
		void framesEditedWhileReading();
		void framesInSecret();
		void withoutSuffix();
		void ownDetails();
		void ownDetailsOfMany();
		void ownDetailsStay();
		void readDetails();
		void twoCatalogsFromOneFolder();
		void typesOfMedium();
		void unwantedFiles();
		void comicsWereArchives();
		void keptAndChosenAgain();
		void scanRefusesCatalogInside();
		void scanRefusesDuplicateName();
		void cancelAndResume();
		void crashedFiles();
		void partlyRead();
		void refresh();
		void chosenThumbSurvives();
		void refreshKeepsMissing();
		void refreshCancelled();
		void refreshUnreachable();
		void refreshWrongMedium();
		void doubtfulMedium();
		void copiedVolume();
		void halfChanged();
		void hiddenDoubt();
		void unnamedElsewhere();
		void failedCreate();
		void replaceAfterCrash();
		void replaceInUse();
		void otherSystem();
		void encrypted();
		void encryptedFilm();
		void refreshFolder();
		void refreshFiles();
		void refreshPartAlbum();
		void refreshPartPaused();
		void refreshAllAgain();
		void refreshChosenFilm();
		void changedPassword();
		void mediumLost();
		void mediumComesBack();
		void catalogBusyForAWhile();
		void catalogBroken();
		void cancelledListing();
		void contentOnly();
		void newBeforeOutdated();
		void preferredFolder();
		void storedInBetween();
		void manyFolders();
		void lockedFileIsReadLater();
		void cancelledFilm();
		void otherSpelling_data();
		void otherSpelling();
		void twins();
		void unreadableFolder();
		void hiddenFiles();
		void daylightSavingTime();
		void changedToUnreadable();
		void deleteRunningJob();
		void serials();
		void substDrive();
		void remove();
		void removeCancelled();
		void removeInPortions();
		void catalogInUse();
		void expectedMedium();
		void writersTakeTurns();
		void twoJobs();
		void sharedDrives();
		void removeOther();
		void newMediumDropsOut();
		void ignoredNames();
		void nameWithColon();
		void busyIsNotDamaged();
		void damagedDetailsStay();
		void shortDropout();
		void keepsWhatIsKnown();
		void numbersGivenAgain();
		void removedMeanwhile();
		void coverOfSuspect();
		void readerSurvives();
		void readerIsReplaced();
		void cdCat();
		void cdCatBroken();
		void cdCatOddities();
		void cdCatTypes();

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
		QString text(const QString &sql)
		{
			QSqlQuery query = mDB->newQuery();
			return (query.exec(sql) && query.next()) ? query.value(0).toString() : QString();
		}
		QString token(DataBase::Id medium) { return text(QString("SELECT token FROM Folder WHERE id = %1").arg(medium)); }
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
		Job::Result refreshAll(DataBase::Id medium, ScanJob::Decision decision, ScanJob::Summary *summary = nullptr)
		{
			ScanJob job(mFile, mSource.path(), medium, [decision](const ScanJob::Summary &) { return decision; });
			const Job::Result result = run(job);
			if(summary != nullptr) *summary = job.summary();
			return result;
		}
		// some systems tell no number for a folder in memory or in a container
		bool knownVolume() const { return !MediumRecord::fromPath(mSource.path()).serials[MediumRecord::thisSystem()].isEmpty(); }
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
	QVERIFY(TestFiles::selectTypes(*mDB));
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
	QCOMPARE(mDB->getSettings()->media(FileType::GT_VIDEO).framesPerVideo, 10);
	QCOMPARE(mDB->getSettings()->media(FileType::GT_VIDEO).quality, 50);
	QCOMPARE(mDB->getSettings()->media(FileType::GT_IMAGE).previewSize, 800);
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

	QCOMPARE(count("SELECT count(*) FROM Folder"), 2);		// not the empty ones
	QCOMPARE(count("SELECT count(*) FROM Entry"), 7);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 4);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 3 AND length(error) > 0"), 3);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 2 + 2 + 11);
	QCOMPARE(count("SELECT count(*) FROM Medium WHERE scanned > 0"), 1);

	EntryDetail detail;
	QVERIFY(detail.load(mDB, count("SELECT id FROM Entry WHERE filename = 'film.avi'")));
	QCOMPARE(detail.durationMs, 10000);
}

// Every file of an album has the same picture, the catalog has it once
void TestCatalog::albumCover()
{
	const QByteArray cover = TestFiles::encoded(TestFiles::picture(500, 500), "JPG");
	QVERIFY(mSource.mkpath("Platte"));
	for(int i = 0; i < 40; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("Platte/%1.flac").arg(i, 2, 10, QChar('0'))), TestFiles::flac({"TITLE=" + QByteArray::number(i), "ALBUM=Platte"}, cover)));
	const DataBase::Id medium = scanSource();
	QVERIFY(medium != 0);
	const auto shared = [&] { return count("SELECT count(*) FROM Detail d JOIN Preview p ON p.entry = d.cover AND p.kind = 0"); };
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 40);
	QCOMPARE(count("SELECT count(DISTINCT entry) FROM Preview"), 1);
	QCOMPARE(shared(), 40);

	// the file with the picture disappears
	const QString owner = text("SELECT filename FROM Entry e JOIN Preview p ON p.entry = e.id LIMIT 1");
	QVERIFY(QFile::remove(mSource.filePath("Platte/" + owner)));
	QCOMPARE(refreshAll(medium, ScanJob::RemoveMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 39);
	QCOMPARE(count("SELECT count(DISTINCT entry) FROM Preview"), 1);
	QCOMPARE(shared(), 39);

	// or gets another one
	const QString second = text("SELECT filename FROM Entry e JOIN Preview p ON p.entry = e.id LIMIT 1");
	QVERIFY(TestFiles::write(mSource.filePath("Platte/" + second), TestFiles::flac({"TITLE=neu"}, TestFiles::encoded(TestFiles::picture(400, 400, 3), "JPG"))));
	QCOMPARE(refreshAll(medium, ScanJob::RemoveMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 39);
	QCOMPARE(count("SELECT count(DISTINCT entry) FROM Preview"), 2);
	QCOMPARE(shared(), 39);
}

void TestCatalog::smallPhotosFromBefore()
{
	addPhoto("a.jpg");
	ScanJob whole(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	QCOMPARE(run(whole), Job::Succeeded);
	QCOMPARE(count("SELECT status FROM Entry"), 0);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 2);

	// as version 0.6 left it when it was paused
	QSqlQuery query = mDB->newQuery();
	QVERIFY(query.exec("UPDATE Entry SET status = 6") && query.exec("DELETE FROM Preview WHERE kind = 1"));
	query.finish();
	ScanJob rest(mFile, mSource.path(), whole.medium(), [](const ScanJob::Summary &) { return ScanJob::RemoveMissing; });
	rest.setContentOnly(true);
	QCOMPARE(run(rest), Job::Succeeded);
	QCOMPARE(count("SELECT status FROM Entry"), 0);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 2);
}

// Renamed in the catalog and on the medium: the next refresh finds nothing new
void TestCatalog::renamedFolder()
{
	addPhoto("old/a.jpg", 1);
	addPhoto("old/below/b.jpg", 2);
	addPhoto("other/c.jpg", 3);
	const DataBase::Id medium = scanSource();
	QVERIFY(medium != 0);
	const QString	   ids	  = text("SELECT group_concat(id || filename) FROM (SELECT id, filename FROM Entry ORDER BY id)");
	const DataBase::Id old	  = text("SELECT id FROM Folder WHERE name = 'old'").toLongLong();
	QSqlQuery query = mDB->newQuery();
	QVERIFY(query.exec("UPDATE Medium SET scanned = 5"));
	query.finish();

	FolderRecord::Renamed result = FolderRecord::NameChanged;
	QVERIFY(FolderRecord::rename(mDB, medium, old, medium, "old", "other", result));
	QCOMPARE(result, FolderRecord::NameTaken);
	QVERIFY(FolderRecord::rename(mDB, medium, old, medium, "somebody else was faster", "new", result));
	QCOMPARE(result, FolderRecord::FolderGone);
	QCOMPARE(count("SELECT count(*) FROM Folder WHERE name = 'old'"), 1);
	QVERIFY(FolderRecord::rename(mDB, medium, old, medium, "old", "new", result));
	QCOMPARE(result, FolderRecord::NameChanged);
	QCOMPARE(count("SELECT scanned FROM Medium"), 5);		// everything was read
	QVERIFY(FolderRecord::rename(mDB, medium, old, medium, "old", "new", result));		// tried again after a lost connection
	QCOMPARE(result, FolderRecord::NameChanged);

	QVERIFY(mSource.rename("old", "new"));
	ScanJob::Summary summary;
	QCOMPARE(refreshAll(medium, ScanJob::RemoveMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.added, 0);
	QCOMPARE(summary.missing, 0);
	QCOMPARE(text("SELECT group_concat(id || filename) FROM (SELECT id, filename FROM Entry ORDER BY id)"), ids);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 6);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status <> 0"), 0);

	for(const char *bad : {"", "  ", ".", "..", "a/b"}) QVERIFY(!FolderRecord::nameProblem(bad).isEmpty());
	for(const char *good : {"a", "What?", "a\\b", "con", "end."}) QVERIFY2(FolderRecord::nameProblem(good).isEmpty(), good);
}

// Refreshed before the catalog was told: the way out that the message names
void TestCatalog::renamedTooLate()
{
	addPhoto("old/a.jpg", 1);
	const DataBase::Id medium = scanSource();
	const QString	   entry  = text("SELECT id FROM Entry");
	const DataBase::Id old	  = text("SELECT id FROM Folder WHERE name = 'old'").toLongLong();
	QVERIFY(mSource.rename("old", "new"));
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 2);

	const DataBase::Id	  second = text("SELECT id FROM Folder WHERE name = 'new'").toLongLong();
	FolderRecord::Renamed result = FolderRecord::NameChanged;
	QVERIFY(FolderRecord::rename(mDB, medium, old, medium, "old", "new", result));
	QCOMPARE(result, FolderRecord::NameTaken);
	QVERIFY(FolderRecord::rename(mDB, medium, second, medium, "new", "new, twice", result));
	QVERIFY(FolderRecord::rename(mDB, medium, old, medium, "old", "new", result));
	QCOMPARE(result, FolderRecord::NameChanged);

	ScanJob::Summary summary;
	QCOMPARE(refreshAll(medium, ScanJob::RemoveMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.added, 0);
	QCOMPARE(summary.missing, 1);
	QCOMPARE(text("SELECT id FROM Entry"), entry);
}

// Without comparing the folders, the rest would be looked for under the new name only
void TestCatalog::renamedUnfinished()
{
	addPhoto("old/a.jpg", 1);
	addPhoto("old/b.jpg", 2);
	const DataBase::Id medium = scanSource();
	const DataBase::Id old	  = text("SELECT id FROM Folder WHERE name = 'old'").toLongLong();
	QSqlQuery query = mDB->newQuery();
	QVERIFY(query.exec("UPDATE Entry SET status = 1 WHERE filename = 'b.jpg'") && query.exec("UPDATE Medium SET scanned = 5"));
	query.finish();
	FolderRecord::Renamed result = FolderRecord::FolderGone;
	QVERIFY(FolderRecord::rename(mDB, medium, old, medium, "old", "new", result));
	QCOMPARE(result, FolderRecord::NameChanged);
	QCOMPARE(count("SELECT scanned FROM Medium"), 0);

	QVERIFY(mSource.rename("old", "new"));
	ScanJob rest(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::RemoveMissing; });
	rest.setContentOnly(true);
	QCOMPARE(run(rest), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 2);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 2);
}

// PDFs need the processor, films the drive: one after the other they are not alike
void TestCatalog::pace()
{
	const qint64 mega = 1024 * 1024;
	Pace		 pace;
	pace.addTotal(FileType::GT_DOCUMENT, 600, 600 * mega);
	pace.addTotal(FileType::GT_VIDEO, 100, 100000 * mega);
	pace.start(1000);
	QCOMPARE(pace.remaining(), -1.0);
	QCOMPARE(pace.recentBytes(), 0.0);

	// 6 threads, 0.1 s on the drive and 6 s of work each: one per second
	qint64 now = 1000;
	for(int i = 0; i < 60; i++) {
		now += 6000;
		pace.add(QList<Pace::File>(6, {FileType::GT_DOCUMENT, mega, 100, 6000}), 6, now);
	}
	QVERIFY(qAbs(pace.recentBytes() - mega) < mega * 0.1);
	QVERIFY(qAbs(pace.recentFiles() - 1.0) < 0.1);
	QVERIFY(qAbs(pace.bytesPerSecond(now) - mega) < mega * 0.1);
	QVERIFY(pace.remaining() > 240.0);

	// 10 s on the drive for each film, and the others have to wait
	for(int i = 0; i < 20; i++) {
		now += 10000;
		pace.add({{FileType::GT_VIDEO, 1000 * mega, 10000, 10000}}, 6, now);
	}
	const double left = 240.0 + 80 * 10.0;
	QVERIFY2(qAbs(pace.remaining() - left) < left * 0.15, qPrintable(QString::number(pace.remaining())));

	// a pause is not the fault of the files
	const double before = pace.remaining();
	now += 3600 * 1000;
	pace.exclude(3600 * 1000);
	now += 10000;
	pace.add({{FileType::GT_VIDEO, 1000 * mega, 10000, 10000}}, 6, now);
	QVERIFY(pace.remaining() < before);
	QVERIFY(pace.recentBytes() > 50 * mega);

	const QList<Pace::Part> parts = pace.parts();
	QCOMPARE(parts.size(), 2);
	QCOMPARE(parts.at(0).type, FileType::GT_VIDEO);
	QCOMPARE(parts.at(0).done, 21);
	QCOMPARE(parts.at(1).done, 360);
	QCOMPARE(parts.at(1).total, 600);
	QCOMPARE(pace.totalBytes(), 100600 * mega);

	// more than was expected
	pace.add(QList<Pace::File>(300, {FileType::GT_DOCUMENT, 0, 1, 1}), 6, now);
	QCOMPARE(pace.parts().at(1).done, 600);
	QVERIFY(pace.remaining() >= 0.0);
}

void TestCatalog::paceOfScan()
{
	for(int i = 0; i < 30; i++) addPhoto(QString("%1.jpg").arg(i), i);
	QVERIFY(TestFiles::write(mSource.filePath("a.avi"), TestFiles::avi(320, 240, 100, 5)));
	qint64 bytes = 0;
	const QFileInfoList files = QDir(mSource.path()).entryInfoList(QDir::Files);
	for(const QFileInfo &file : files) bytes += file.size();

	const auto check = [](const JobProgress &last, qint64 files, qint64 bytes) {
		qint64 done = 0, total = 0;
		for(const Pace::Part &part : last.parts) {
			done  += part.done;
			total += part.total;
		}
		return last.estimates && (done == files) && (total == files) && (last.bytes == bytes) && (last.totalBytes == bytes) && (last.count == files);
	};
	JobProgress last;
	bool		found = false;
	ScanJob		job(mFile, mSource.path(), "M", FolderRecord::FR_HDD);
	connect(&job, &Job::progress, &job, [&](const JobProgress &state) {
		found = found || (state.searching && !state.estimates);
		last  = state;
	}, Qt::DirectConnection);
	QCOMPARE(run(job), Job::Succeeded);
	QVERIFY(found);
	QVERIFY(check(last, files.size(), bytes));

	// one that is continued knows only the rest
	QSqlQuery query = mDB->newQuery();
	QVERIFY(query.exec("UPDATE Entry SET status = 1 WHERE filename IN ('1.jpg', 'a.avi')"));
	query.finish();
	const qint64 rest = QFileInfo(mSource.filePath("1.jpg")).size() + QFileInfo(mSource.filePath("a.avi")).size();
	JobProgress	 end;
	ScanJob		 more(mFile, mSource.path(), job.medium(), nullptr);
	more.setContentOnly(true);
	connect(&more, &Job::progress, &more, [&](const JobProgress &state) { end = state; }, Qt::DirectConnection);
	QCOMPARE(run(more), Job::Succeeded);
	QCOMPARE(end.totalBytes, rest);
	QVERIFY(check(end, 2, rest));
}

void TestCatalog::driveKinds_data()
{
	QTest::addColumn<int>("chosen");
	QTest::addColumn<int>("medium");
	QTest::addColumn<bool>("optical");
	QTest::addColumn<bool>("solid");
	QTest::addColumn<int>("kind");

	const auto add = [](const char *name, Drive::Kind chosen, FolderRecord::Type medium, bool optical, bool solid, Drive::Kind kind) {
		QTest::newRow(name) << static_cast<int>(chosen) << static_cast<int>(medium) << optical << solid << static_cast<int>(kind);
	};
	add("nobody knows", Drive::Automatic, FolderRecord::FR_FOLDER, false, false, Drive::HardDisk);
	add("network", Drive::Automatic, FolderRecord::FR_NETWORK, false, false, Drive::HardDisk);
	add("disk", Drive::Automatic, FolderRecord::FR_HDD, false, false, Drive::HardDisk);
	add("stick", Drive::Automatic, FolderRecord::FR_FLASH, false, false, Drive::Flash);
	add("CD", Drive::Automatic, FolderRecord::FR_CD, false, false, Drive::Optical);
	add("DVD", Drive::Automatic, FolderRecord::FR_DVD, false, false, Drive::Optical);
	add("Blu-ray", Drive::Automatic, FolderRecord::FR_BD, false, false, Drive::Optical);
	add("CD copied to an SSD", Drive::Automatic, FolderRecord::FR_CD, false, true, Drive::Solid);
	add("SSD in the network", Drive::Solid, FolderRecord::FR_NETWORK, false, false, Drive::Solid);
	add("chosen against the type", Drive::HardDisk, FolderRecord::FR_CD, false, true, Drive::HardDisk);
	add("chosen stick", Drive::Flash, FolderRecord::FR_NETWORK, false, false, Drive::Flash);
	add("a CD stays one", Drive::Solid, FolderRecord::FR_HDD, true, false, Drive::Optical);
}

void TestCatalog::driveKinds()
{
	QFETCH(int, chosen);
	QFETCH(int, medium);
	QFETCH(bool, optical);
	QFETCH(bool, solid);
	QFETCH(int, kind);

	QCOMPARE(static_cast<int>(Drive::kindOf(Drive::kindFrom(chosen), static_cast<FolderRecord::Type>(medium), optical, solid)), kind);
	QCOMPARE(Drive::kindFrom(99), Drive::Automatic);

	// with each of them everything is read
	for(int i = 0; i < 8; i++) addPhoto(QString("%1.jpg").arg(i), i);
	ScanJob job(mFile, mSource.path(), "M", static_cast<FolderRecord::Type>(medium));
	job.setDrive(static_cast<Drive::Kind>(chosen));
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 8);
}

// What names say about films came later: it is added once, and older programs may go on
void TestCatalog::filmRecords()
{
	QVERIFY(QFile(mSource.filePath("Alien Open.Matte 1080p.mkv")).open(QIODevice::WriteOnly));
	QVERIFY(QFile(mSource.filePath("Heat DC.mkv")).open(QIODevice::WriteOnly));
	scanSource();
	QCOMPARE(count("SELECT count(*) FROM Film"), 2);
	QCOMPARE(count("SELECT marks FROM Film WHERE key = 'alien'"), static_cast<int>(FilmTitle::OpenMatte));

	// a catalog of an older version
	for(const char *sql : {"DROP TABLE FilmApart", "DROP TABLE Film", "DROP TRIGGER FilmRenamed", "DROP INDEX FilmContent"}) {
		QSqlQuery query = mDB->newQuery();
		QVERIFY(query.exec(sql));
	}
	mDB->close();
	QVERIFY(mDB->open());
	QCOMPARE(count("SELECT count(*) FROM Film"), 0);
	QVERIFY(FilmRecord::fill(mDB));
	QCOMPARE(count("SELECT count(*) FROM Film"), 2);

	// renamed by a program that does not know the table
	count("UPDATE Entry SET filename = 'Heat 2 UNCUT.mkv' WHERE id = (SELECT max(id) FROM Entry)");
	QCOMPARE(count("SELECT count(*) FROM Film"), 1);
	QVERIFY(FilmRecord::fill(mDB));
	QCOMPARE(count("SELECT marks FROM Film WHERE key = 'heat 2'"), static_cast<int>(FilmTitle::Uncut));

	// named by the owner: kept in the catalog, and undone
	QVERIFY(FilmRecord::setNaming(mDB, FilmNaming({}, {"Heat"})));
	QCOMPARE(count("SELECT count(*) FROM Film WHERE key LIKE '%heat%'"), 0);
	mDB->close();
	QVERIFY(mDB->open() && FilmRecord::fill(mDB));
	QCOMPARE(mDB->getSettings()->naming().words(), QStringList({"Heat"}));
	QCOMPARE(count("SELECT count(*) FROM Film WHERE key LIKE '%heat%'"), 0);
	QVERIFY(mDB->getSettings()->save(mDB));		// does not take it away
	QVERIFY(FilmRecord::setNaming(mDB, FilmNaming()));
	QCOMPARE(count("SELECT marks FROM Film WHERE key = 'heat 2'"), static_cast<int>(FilmTitle::Uncut));

	// not the last one
	count("UPDATE Entry SET filename = 'Zorro.mkv' WHERE id = (SELECT min(id) FROM Entry)");
	QVERIFY(FilmRecord::fill(mDB));
	QCOMPARE(count("SELECT count(*) FROM Film WHERE key = 'zorro'"), 1);

	// made with older rules
	count("UPDATE Film SET rules = 0, key = 'x'");
	QVERIFY(FilmRecord::fill(mDB));
	QCOMPARE(count("SELECT count(*) FROM Film WHERE key = 'x'"), 0);
	QCOMPARE(count("SELECT count(*) FROM Film"), 2);

	// marked as different, in whatever order; one that was renamed meanwhile is another file
	QList<EntryRef> films;
	QSqlQuery		query = mDB->newQuery();
	QVERIFY(query.exec("SELECT id, folder, filename FROM Entry ORDER BY id"));
	while(query.next()) films << EntryRef{query.value(0).toLongLong(), query.value(1).toLongLong(), query.value(2).toString()};
	query.finish();
	QCOMPARE(films.size(), 2);
	EntryRef other = films.at(1);
	other.name = "x.mkv";
	QVERIFY(FilmRecord::setApart(mDB, {{films.at(0), other}}, true));
	QCOMPARE(count("SELECT count(*) FROM FilmApart"), 0);
	QVERIFY(FilmRecord::setApart(mDB, {{films.at(0), films.at(1)}, {films.at(1), films.at(0)}}, true));
	QCOMPARE(count("SELECT count(*) FROM FilmApart"), 1);
	QVERIFY(FilmRecord::setApart(mDB, {{films.at(1), films.at(0)}}, false));
	QCOMPARE(count("SELECT count(*) FROM FilmApart"), 0);
	QVERIFY(FilmRecord::setApart(mDB, {{films.at(0), films.at(1)}}, true));

	// somebody else is writing while the catalog lacks only what came later: the marks are still seen
	count("DROP TABLE FilmNaming");
	{
		DataBase other, late;
		other.setFile(mFile);
		QVERIFY(other.init() && other.open());
		QVERIFY(other.newQuery().exec("DROP TABLE FilmNaming") && other.newQuery().exec("BEGIN IMMEDIATE"));
		late.setFile(mFile);
		QVERIFY(late.init() && late.open());
		QList<FilmRecord::Pair> pairs;
		QVERIFY(FilmRecord::loadApart(&late, pairs));
		QCOMPARE(pairs.size(), 1);
		QVERIFY(other.newQuery().exec("ROLLBACK"));
		QVERIFY(FilmRecord::setNaming(&late, FilmNaming({}, {"Heat"})) && FilmRecord::setNaming(&late, FilmNaming()));		// made now
	}

	// somebody else is writing for long: an old catalog opens all the same, only without the tables
	count("DROP TABLE FilmApart");
	count("DROP TABLE Film");
	mDB->close();
	{
		DataBase other, late;
		other.setFile(mFile);
		QVERIFY(other.init() && other.open());
		QVERIFY(other.newQuery().exec("DROP TABLE FilmApart") && other.newQuery().exec("DROP TABLE Film") && other.newQuery().exec("BEGIN IMMEDIATE"));
		QElapsedTimer timer;
		timer.start();
		late.setFile(mFile);
		QVERIFY(late.init() && late.open() && FilmRecord::fill(&late));
		QVERIFY2(timer.elapsed() < 5000, qPrintable(QString::number(timer.elapsed())));
		QVERIFY(!FilmRecord::setApart(&late, {{films.at(0), films.at(1)}}, true));		// it would be forgotten
		QVERIFY(other.newQuery().exec("COMMIT"));
	}
	QVERIFY(mDB->open() && FilmRecord::fill(mDB));
	QVERIFY(FilmRecord::setApart(mDB, {{films.at(0), films.at(1)}}, true));
	QCOMPARE(count("SELECT count(*) FROM FilmApart"), 1);
	count("DELETE FROM Entry");
	QCOMPARE(count("SELECT count(*) FROM Film"), 0);
	QCOMPARE(count("SELECT count(*) FROM FilmApart"), 0);
}

// What the catalog calls a copy is not always one
void TestCatalog::copiesThatStay()
{
	QVERIFY(QDir(mSource.path()).mkpath("Movies"));
	const auto film = [this](const QString &name, const QByteArray &content) { return TestFiles::write(mSource.filePath("Movies/" + name), content); };
	QByteArray good(400000, 'a'), broken = good;
	for(qsizetype i = 200000; i < broken.size(); i++) broken[i] = '\0';
	QVERIFY(film("Alien.avi", good) && film("Alien 720p.avi", good) && film("Heat.avi", good) && film("Heat 720p.avi", broken) && film("Zulu (1964).avi", "1") && film("Zulu.avi", "22") && film("Zulu (2007).avi", "333"));
	scanSource();
	// nothing in them can be read as a film, that is not the matter here
	count("UPDATE Entry SET status = 0, fingerprint = CASE WHEN filename LIKE 'Zulu%' THEN NULL ELSE X'01' END");

	count("INSERT OR REPLACE INTO Detail (entry, duration) SELECT id, 6000000 FROM Entry");
	const auto run = [this](const QString &group, const QStringList &removed) {
		QList<CopyCheck::File> files;
		QSqlQuery			   query = mDB->newQuery();
		CopyCheck::Result	   result;
		query.exec("SELECT id, folder, filename FROM Entry WHERE filename LIKE '" + group + "%' ORDER BY id");
		QStringList still = removed;
		while(query.next()) files << CopyCheck::File{{query.value(0).toLongLong(), query.value(1).toLongLong(), query.value(2).toString()}, 1, still.removeOne(query.value(2).toString()), false};
		query.finish();
		if(!CopyCheck::run(mDB, files, result)) return QString("failed");
		result.lost.sort();
		return result.lost.join('|') + "/" + result.away.join('|');
	};
	QCOMPARE(run("Alien", {"Alien.avi"}), QString("/"));
	QCOMPARE(run("Alien", {"Alien.avi", "Alien 720p.avi"}), QString("Alien 720p.avi|Alien.avi/"));
	QCOMPARE(run("Heat", {"Heat.avi"}), QString("Heat.avi/"));		// the other one is empty behind the beginning
	QCOMPARE(run("Zulu", {"Zulu (1964).avi"}), QString("/"));
	QCOMPARE(run("Zulu", {"Zulu (1964).avi", "Zulu.avi"}), QString("Zulu (1964).avi/"));		// that of 2007 is another film
	count("UPDATE Entry SET status = " + QString::number(EntryRecord::ES_FAILED) + " WHERE filename = 'Alien 720p.avi'");
	QCOMPARE(run("Alien", {"Alien.avi"}), QString("Alien.avi/"));
	count("UPDATE Entry SET status = 0");
	// Another copy of the same film: its end is missing, though it has its full size, or it is
	// shorter than it says itself
	{
		const QString	 other = mSource.filePath("Movies/Zulu.avi");
		QFile file(other);
		QVERIFY(file.open(QIODevice::ReadOnly));
		const QByteArray good = file.readAll();
		file.close();
		const auto with = [&](const QByteArray &data) {
			const bool ok = TestFiles::write(other, data);
			count("UPDATE Entry SET filesize = " + QString::number(data.size()) + " WHERE filename = 'Zulu.avi'");
			return ok ? run("Zulu", {"Zulu (1964).avi"}) : QString("cannot write");
		};
		const QByteArray body(100000, 'x');
		const auto		 le	  = [](quint32 value) { QByteArray data(4, 0); qToLittleEndian(value, data.data()); return data; };
		const auto		 be	  = [](quint32 value) { QByteArray data(4, 0); qToBigEndian(value, data.data()); return data; };
		const QByteArray mkv  = QByteArray::fromHex("1a45dfa384") + "abcd" + QByteArray::fromHex("18538067");
		QCOMPARE(with(body + QByteArray(100000, 0)), QString("Zulu (1964).avi/"));
		QCOMPARE(with(body), QString("/"));
		QCOMPARE(with("RIFF" + le(100000) + body), QString("/"));
		QCOMPARE(with("RIFF" + le(100009) + body), QString("Zulu (1964).avi/"));
		// a large one has several pieces, the last one may be cut off
		QCOMPARE(with("RIFF" + le(100000) + body + "RIFF" + le(100000) + body), QString("/"));
		QCOMPARE(with("RIFF" + le(100000) + body + "RIFF" + le(100009) + body), QString("Zulu (1964).avi/"));
		QCOMPARE(with("RIFF" + le(100000) + body + "RIFF" + le(100000) + body + "RIFF" + le(200000) + body), QString("Zulu (1964).avi/"));
		QCOMPARE(with("RIFF" + le(100000) + body + "something else"), QString("/"));
		QCOMPARE(with(mkv + QByteArray::fromHex("01000000000186a0") + body), QString("/"));
		QCOMPARE(with(mkv + QByteArray::fromHex("01000000000186a1") + body), QString("Zulu (1964).avi/"));
		QCOMPARE(with(mkv + QByteArray::fromHex("01ffffffffffffff") + body), QString("/"));		// it does not say
		QCOMPARE(with(be(12) + "ftypisom" + be(100008) + "mdat" + body), QString("/"));
		QCOMPARE(with(be(12) + "ftypisom" + be(100009) + "mdat" + body), QString("Zulu (1964).avi/"));
		const QByteArray mp4 = be(12) + "ftypisom" + be(100008) + "mdat" + body, index = be(16) + "moov12345678";
		QCOMPARE(with(mp4 + index + "TAG" + QByteArray(125, 'x')), QString("/"));		// something behind it
		QCOMPARE(with(mp4 + index + be(100008) + "free" + QByteArray(100000, 0)), QString("/"));
		QCOMPARE(with(mp4 + index + QByteArray(100000, 0)), QString("/"));
		QCOMPARE(with(mp4 + QByteArray(100000, 0)), QString("Zulu (1964).avi/"));		// its index is missing
		QCOMPARE(with(be(12) + "ftypisom" + index + be(200008) + "mdat" + body + QByteArray(100000, 0)), QString("Zulu (1964).avi/"));
		with(good);
	}
	// nobody has looked into the other one, or it cannot be opened any more
	count("DELETE FROM Detail WHERE entry = (SELECT id FROM Entry WHERE filename = 'Zulu.avi')");
	QCOMPARE(run("Zulu", {"Zulu (1964).avi"}), QString("Zulu (1964).avi/"));
	count("INSERT OR REPLACE INTO Detail (entry, duration) SELECT id, 6000000 FROM Entry");
	QCOMPARE(run("Zulu", {"Zulu (1964).avi"}), QString("/"));
#ifndef Q_OS_WIN
	const QString closed = mSource.filePath("Movies/Zulu.avi");
	const auto	  before = QFile::permissions(closed);
	QVERIFY(QFile::setPermissions(closed, QFile::Permissions()));
	if(!QFile(closed).open(QIODevice::ReadOnly)) QCOMPARE(run("Zulu", {"Zulu (1964).avi"}), QString("Zulu (1964).avi/"));
	QVERIFY(QFile::setPermissions(closed, before));
#endif

	// the same folder once more, as another medium: one file, two entries
	ScanJob again(mFile, mSource.filePath("Movies"), "Movies again", FolderRecord::FR_HDD);
	QSignalSpy spy(&again, &Job::finished);
	again.start();
	QVERIFY(spy.wait(30000));
	count("UPDATE Entry SET status = 0, fingerprint = X'01' WHERE filename LIKE 'Alien%'");
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE filename = 'Alien.avi'"), 2);
	count("DELETE FROM Entry WHERE filename = 'Alien 720p.avi'");
	QCOMPARE(run("Alien", {"Alien.avi"}), QString("Alien.avi/"));

	// gone meanwhile, or its disk is
	count("UPDATE Entry SET fingerprint = X'02' WHERE filename = 'Alien.avi'");
	QVERIFY(QFile::remove(mSource.filePath("Movies/Heat 720p.avi")));
	QCOMPARE(run("Heat", {"Heat.avi"}), QString("/Heat.avi"));
}

// There is no way to take over a catalog of an older version, and it stays as it is
void TestCatalog::olderCatalog()
{
	count("PRAGMA user_version = 3");
	mDB->close();
	const auto content = [this] {
		QFile file(mFile);
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
	};
	const QByteArray before = content();
	QVERIFY(!mDB->open());
	QVERIFY2(mDB->errorText().contains("older version"), qPrintable(mDB->errorText()));
	QCOMPARE(content(), before);
	QVERIFY(!before.isEmpty());

	DataBase other;
	QVERIFY(other.init());
	other.setFile(mDir->filePath("new.thumbarium"));
	QVERIFY(other.create());
	mDB->setFile(other.file());
	QVERIFY(mDB->open());
}

void TestCatalog::settingsByType()
{
	CatalogSettings settings;
	settings.fillIn();
	QCOMPARE(settings.media(FileType::GT_DOCUMENT).previewSize, 1280);
	QCOMPARE(settings.media(FileType::GT_IMAGE).previewSize, 800);
	QVERIFY(!settings.fields("a.mkv", FileType::GT_VIDEO).isEmpty());

	CatalogSettings::Values films, mkv;
	films.framesPerVideo = 5;
	films.quality		 = 70;
	films.fields		 = QStringList{"Actors"};
	mkv.framesPerVideo	 = 3;
	mkv.fields			 = QStringList();
	settings.setValues(CatalogSettings::key(FileType::GT_VIDEO), films);
	settings.setValues("mkv", mkv);
	QVERIFY(settings.save(mDB));
	QVERIFY(!mDB->transactionActive());
	CatalogSettings loaded;
	QVERIFY(loaded.load(mDB));
	QCOMPARE(loaded.media("a.avi", FileType::GT_VIDEO).framesPerVideo, 5);
	QCOMPARE(loaded.media("a.MKV", FileType::GT_VIDEO).framesPerVideo, 3);
	QCOMPARE(loaded.media("a.MKV", FileType::GT_VIDEO).quality, 70);
	QCOMPARE(loaded.media("a.MKV", FileType::GT_VIDEO).frameSize, 480);
	QCOMPARE(loaded.media("a.mkv", FileType::GT_AUDIO).quality, 50);		// not what the name says
	QCOMPARE(loaded.fields("a.avi", FileType::GT_VIDEO), QStringList{"Actors"});
	QCOMPARE(loaded.fields("a.mkv", FileType::GT_VIDEO), QStringList());

	QVERIFY(loaded.looksSame(settings, "a.mkv", FileType::GT_VIDEO));
	mkv.framesPerVideo = std::nullopt;
	loaded.setValues("mkv", mkv);
	QVERIFY(!loaded.looksSame(settings, "a.mkv", FileType::GT_VIDEO));
	QVERIFY(loaded.looksSame(settings, "a.avi", FileType::GT_VIDEO));
}

// Only files that would look different are read again, and nothing gets worse meanwhile
void TestCatalog::otherSettings()
{
	const CatalogSettings before = *mDB->getSettings();
	addPhoto("a.jpg");
	addPhoto("damaged.jpg", 1);
	QVERIFY(TestFiles::write(mSource.filePath("a.avi"), TestFiles::avi(320, 240, 100, 5)));
	QVERIFY(TestFiles::write(mSource.filePath("b.divx"), TestFiles::avi(320, 240, 100, 5)));
	QVERIFY(TestFiles::write(mSource.filePath("big.jpg"), TestFiles::encoded(TestFiles::picture(1600, 800), "JPG")));
	const DataBase::Id medium = scanSource();
	const auto frames = [this](const char *name) { return count(QString("SELECT count(*) FROM Preview WHERE kind = 2 AND entry = (SELECT id FROM Entry WHERE filename = '%1')").arg(name)); };
	QCOMPARE(frames("a.avi"), 10);
	QCOMPARE(frames("b.divx"), 10);

	CatalogSettings::Values photos, divx;
	divx.framesPerVideo = 12;
	photos.previewSize	= 1400;
	mDB->getSettings()->setValues("divx", divx);
	QVERIFY(mDB->getSettings()->save(mDB));
	OutdateJob films(mFile, before, *mDB->getSettings());
	const auto number = [this](const QString &sql, const char *name) { return count(sql + QString(" AND entry = (SELECT id FROM Entry WHERE filename = '%1')").arg(name)); };
	const DataBase::Id chosen = count("SELECT id FROM Entry WHERE filename = 'b.divx'");
	const int		   title  = number("SELECT timems FROM Preview WHERE kind = 2 AND position = 3", "b.divx");
	QVERIFY(ThumbnailRecord::chooseFrame(mDB, chosen, title));
	QCOMPARE(run(films), Job::Succeeded);
	QCOMPARE(films.files(), 1);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 5 AND filename = 'b.divx'"), 1);
	QCOMPARE(frames("b.divx"), 10);
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(frames("a.avi"), 10);
	QCOMPARE(frames("b.divx"), 12);
	// the picture somebody chose is still from the same moment, although all others are not
	QCOMPARE(number("SELECT timems FROM Preview WHERE kind = 0", "b.divx"), title);
	QCOMPARE(number(QString("SELECT count(*) FROM Preview WHERE kind = 2 AND timems = %1").arg(title), "b.divx"), 1);

	// smaller at once, larger again from the medium: at the same moments if somebody chose them
	{
		QSqlQuery query = mDB->newQuery();
		QVERIFY(query.exec("DELETE FROM Preview WHERE kind = 2 AND position NOT IN (1, 2, 6) AND entry = (SELECT id FROM Entry WHERE filename = 'a.avi')"));
		QVERIFY(query.exec("UPDATE Entry SET curated = 1 WHERE filename = 'a.avi'"));
	}
	const QString		  moments = "SELECT sum(timems * timems) FROM Preview WHERE kind = 2";
	const int			  same	  = number(moments, "a.avi");
	const CatalogSettings large	  = *mDB->getSettings();
	CatalogSettings::Values films160, films300;
	films160.frameSize = 160;
	films300.frameSize = 300;
	mDB->getSettings()->setValues(CatalogSettings::key(FileType::GT_VIDEO), films160);
	QVERIFY(mDB->getSettings()->save(mDB));
	const CatalogSettings little = *mDB->getSettings();
	ShrinkJob			  shrink(mFile, large, little);
	QCOMPARE(run(shrink), Job::Succeeded);
	QCOMPARE(shrink.files(), 2);
	QCOMPARE(count("SELECT max(width) FROM Preview WHERE kind = 2"), 160);
	mDB->getSettings()->setValues(CatalogSettings::key(FileType::GT_VIDEO), films300);
	QVERIFY(mDB->getSettings()->save(mDB));
	OutdateJob grow(mFile, little, *mDB->getSettings());
	QCOMPARE(run(grow), Job::Succeeded);
	QCOMPARE(count("SELECT max(width) FROM Preview WHERE kind = 2"), 160);		// until it is refreshed
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT min(width) FROM Preview WHERE kind = 2"), 300);
	QCOMPARE(frames("a.avi"), 3);
	QCOMPARE(number(moments, "a.avi"), same);
	QCOMPARE(number("SELECT timems FROM Preview WHERE kind = 0", "b.divx"), title);

	const CatalogSettings then = *mDB->getSettings();
	mDB->getSettings()->setValues(CatalogSettings::key(FileType::GT_IMAGE), photos);
	QVERIFY(mDB->getSettings()->save(mDB));
	OutdateJob pictures(mFile, then, *mDB->getSettings());
	QCOMPARE(run(pictures), Job::Succeeded);
	QCOMPARE(pictures.files(), 3);

	// this one cannot be read any more, although it is the same: it keeps what it has
	const QString damaged = mSource.filePath("damaged.jpg");
	const qint64  size	  = QFileInfo(damaged).size();
	const QDateTime time  = QFileInfo(damaged).lastModified();
	QVERIFY(TestFiles::write(damaged, QByteArray(size, 'x')));
	QFile file(damaged);
	QVERIFY(file.open(QIODevice::ReadWrite) && file.setFileTime(time, QFileDevice::FileModificationTime));
	file.close();
	QSqlQuery query = mDB->newQuery();
	query.prepare("UPDATE Entry SET fingerprint = ? WHERE filename = 'damaged.jpg'");
	query.addBindValue(QCryptographicHash::hash(QByteArray::number(size) + QByteArray(size, 'x').left(64 * 1024), QCryptographicHash::Sha1));
	QVERIFY(size < 64 * 1024);
	QVERIFY(query.exec());
	query.finish();

	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status IN (5, 6)"), 0);
	QCOMPARE(count("SELECT max(width) FROM Preview WHERE kind = 1 AND entry IN (SELECT id FROM Entry WHERE filename IN ('a.jpg', 'big.jpg'))"), 1400);
	QCOMPARE(count("SELECT count(*) FROM Preview WHERE kind = 1 AND entry IN (SELECT id FROM Entry WHERE generictype = 1)"), 3);
	QCOMPARE(count("SELECT status FROM Entry WHERE filename = 'damaged.jpg'"), 3);
	QCOMPARE(count("SELECT count(*) FROM Detail d JOIN Entry e ON e.id = d.entry WHERE e.filename = 'damaged.jpg'"), 1);
}

// Smaller pictures come from those in the catalog, the medium is not needed
void TestCatalog::smallerPictures_data()
{
	QTest::addColumn<bool>("encrypted");
	QTest::newRow("open") << false;
	QTest::newRow("content") << true;
}

void TestCatalog::smallerPictures()
{
	QFETCH(bool, encrypted);
	DataBase	  own;
	const QString file = mDir->filePath(encrypted ? "smaller-content.thumbarium" : "smaller-open.thumbarium");
	own.setFile(file);
	QVERIFY(own.init() && own.create(encrypted ? "password 1" : QString()));
	QSqlQuery  query  = own.newQuery();
	const auto number = [&own](const QString &sql) {
		QSqlQuery one = own.newQuery();
		return (one.exec(sql) && one.next()) ? one.value(0).toInt() : -1;
	};
	const auto add = [&](DataBase::Id id, const QString &name, FileType::Generic type, int curated) {
		return query.exec(QString("INSERT INTO Entry (id, filename, folder, generictype, status, curated) VALUES (%1, '%2', 1, %3, 0, %4)").arg(id).arg(name).arg(static_cast<int>(type)).arg(curated));
	};
	const auto picture = [&](DataBase::Id entry, MediaPreview::Kind kind, int position, qint64 ms, const QSize &size) {
		ThumbnailRecord record(&own);
		MediaPreview	preview = MediaReader::makePreview(TestFiles::picture(size.width(), size.height()), kind, 5000, 90);
		preview.position		= position;
		preview.timeMs			= ms;
		record.setEntry(entry);
		record.setPreview(preview);
		return record.save();
	};
	QVERIFY(query.exec("INSERT INTO Folder (id, name) VALUES (1, 'Disk')"));
	QVERIFY(add(1, "a.jpg", FileType::GT_IMAGE, 0) && add(2, "small.jpg", FileType::GT_IMAGE, 0) && add(3, "a.avi", FileType::GT_VIDEO, 0) && add(4, "chosen.avi", FileType::GT_VIDEO, 1) && add(120, "far.jpg", FileType::GT_IMAGE, 0));
	for(int id : {1, 120}) QVERIFY(picture(id, MediaPreview::Thumb, 0, 0, {256, 128}) && picture(id, MediaPreview::Large, 0, 0, {800, 400}));
	QVERIFY(picture(2, MediaPreview::Thumb, 0, 0, {90, 60}) && picture(2, MediaPreview::Large, 0, 0, {90, 60}));
	for(int id : {3, 4}) {
		QVERIFY(picture(id, MediaPreview::Thumb, 0, 2000, {256, 128}));		// the user chose the second one
		for(int i = 0; i < 10; i++) QVERIFY(picture(id, MediaPreview::Frame, i, (i + 1) * 1000, {480, 240}));
	}
	query.finish();
	const CatalogSettings before = *own.getSettings();
	const auto			  image  = [&own](int entry) {
		QSqlQuery one = own.newQuery();
		return (one.exec(QString("SELECT image FROM Preview WHERE kind = 1 AND entry = %1").arg(entry)) && one.next()) ? one.value(0).toByteArray() : QByteArray();
	};
	const QByteArray small = image(2);

	CatalogSettings			after = before;
	CatalogSettings::Values photos, films;
	photos.previewSize	 = 300;
	photos.thumbSize	 = 512;		// larger ones are not made of nothing
	films.frameSize		 = 200;
	films.framesPerVideo = 4;
	after.setValues(CatalogSettings::key(FileType::GT_IMAGE), photos);
	QCOMPARE(after.changes(before, "a.jpg", FileType::GT_IMAGE), CatalogSettings::Smaller | CatalogSettings::Larger);
	QCOMPARE(after.changes(before, "a.avi", FileType::GT_VIDEO), 0);
	{
		ShrinkJob job(file, before, after);
		QCOMPARE(run(job), Job::Succeeded);
		QCOMPARE(job.files(), 2);
	}
	QCOMPARE(number("SELECT count(*) FROM Preview WHERE kind = 1 AND width = 300 AND height = 150"), 2);
	QCOMPARE(number("SELECT max(width) FROM Preview WHERE kind = 0"), 256);
	QCOMPARE(image(2), small);
	QCOMPARE(number("SELECT count(*) FROM Preview WHERE kind = 2 AND width = 480"), 20);

	after.setValues(CatalogSettings::key(FileType::GT_VIDEO), films);
	{
		ShrinkJob job(file, std::nullopt, after);
		QCOMPARE(run(job), Job::Succeeded);
		QCOMPARE(job.files(), 3);		// both films, and the small photo for its quality
	}
	QCOMPARE(number("SELECT count(*) FROM Preview WHERE kind = 2 AND entry = 4"), 10);		// somebody chose them
	QCOMPARE(number("SELECT count(*) FROM Preview WHERE kind = 2 AND entry = 3"), 4);
	QCOMPARE(number("SELECT max(width) FROM Preview WHERE kind = 2"), 200);
	QCOMPARE(number("SELECT max(position) FROM Preview WHERE kind = 2 AND entry = 3"), 3);
	QCOMPARE(number("SELECT count(*) FROM Preview WHERE kind = 2 AND entry = 3 AND timems = 2000"), 1);
	QCOMPARE(number("SELECT count(*) FROM Entry WHERE status <> 0"), 0);
	QCOMPARE(number("PRAGMA freelist_count"), 0);

	// all of them can be read, and are as large as the catalog says
	ThumbnailRecord::prepareFullSelectQuery(query);
	QVERIFY(query.exec());
	int seen = 0;
	while(query.next()) {
		ThumbnailRecord record(&own);
		record.setFromQuery(query);
		QCOMPARE(QImage::fromData(record.getImageData()).size(), record.getPreview().size);
		seen++;
	}
	QCOMPARE(seen, 5 + 3 + 14);
	query.finish();

	// quality included: nobody knows with which one they were made, so it goes by what it brings
	CatalogSettings best = after;
	photos.quality		 = films.quality = 95;
	best.setValues(CatalogSettings::key(FileType::GT_IMAGE), photos);
	best.setValues(CatalogSettings::key(FileType::GT_VIDEO), films);
	ShrinkJob nothing(file, std::nullopt, best);
	QCOMPARE(run(nothing), Job::Succeeded);
	QCOMPARE(nothing.files(), 0);
	photos.quality = 50;

	ShrinkJob again(file, std::nullopt, after);
	QCOMPARE(run(again), Job::Succeeded);
	QCOMPARE(again.files(), 0);

	// less quality: smaller, but the same size
	const int bytes = number("SELECT sum(length(image)) FROM Preview WHERE entry = 1");
	CatalogSettings worse = after;
	photos.quality		  = 20;
	worse.setValues(CatalogSettings::key(FileType::GT_IMAGE), photos);
	ShrinkJob less(file, after, worse);
	QCOMPARE(run(less), Job::Succeeded);
	QVERIFY(number("SELECT sum(length(image)) FROM Preview WHERE entry = 1") < bytes);
	QCOMPARE(number("SELECT width FROM Preview WHERE kind = 1 AND entry = 1"), 300);
	photos.quality = 5;
	worse.setValues(CatalogSettings::key(FileType::GT_IMAGE), photos);
	const int lessBytes = number("SELECT sum(length(image)) FROM Preview WHERE entry = 1");
	ShrinkJob later(file, std::nullopt, worse);		// with the button, after a no
	QCOMPARE(run(later), Job::Succeeded);
	QVERIFY(number("SELECT sum(length(image)) FROM Preview WHERE entry = 1") < lessBytes);

	// a damaged picture among those that would remain: nothing of the film is given up
	QVERIFY(query.exec("UPDATE Preview SET image = x'' WHERE kind = 2 AND entry = 3"));
	films.framesPerVideo = 2;
	films.quality		 = std::nullopt;
	worse.setValues(CatalogSettings::key(FileType::GT_VIDEO), films);
	ShrinkJob damaged(file, std::nullopt, worse);
	QCOMPARE(run(damaged), Job::Succeeded);
	QCOMPARE(number("SELECT count(*) FROM Preview WHERE kind = 2 AND entry = 3"), 4);

	// a film where only the number changes, but somebody chose its pictures
	QCOMPARE(worse.changes(after, "a.avi", FileType::GT_VIDEO), int(CatalogSettings::Smaller));
	QCOMPARE(worse.changes(after, "a.avi", FileType::GT_VIDEO, true), 0);
}

void TestCatalog::ownDetails()
{
	addPhoto("a.jpg");
	addPhoto("b.jpg", 1);
	QVERIFY(scanSource() != 0);
	const DataBase::Id a = count("SELECT id FROM Entry WHERE filename = 'a.jpg'"), folder = count("SELECT folder FROM Entry WHERE filename = 'a.jpg'");
	const EntryRef	   file{a, folder, "a.jpg"};
	int				   skipped = -1;

	QVERIFY(EntryMeta::write(mDB, {file}, {{"Cast", {"One", "Two"}, false}, {"Year", {"1984"}, false}}, skipped));
	QCOMPARE(skipped, 0);
	EntryMeta::Values values;
	QVERIFY(EntryMeta::load(mDB, a, values));
	QCOMPARE(values, EntryMeta::Values({{"Cast", "One"}, {"Cast", "Two"}, {"Year", "1984"}}));

	// replaced where it was, removed, and nothing twice when it runs again
	for(int i = 0; i < 2; i++) QVERIFY(EntryMeta::write(mDB, {file}, {{"Cast", {"Three"}, false}, {"Year", {"1985"}, true}}, skipped));
	QVERIFY(EntryMeta::load(mDB, a, values));
	QCOMPARE(values, EntryMeta::Values({{"Cast", "Three"}, {"Year", "1984"}, {"Year", "1985"}}));
	QVERIFY(EntryMeta::write(mDB, {file}, {{"Year", {}, false}}, skipped));
	QVERIFY(EntryMeta::load(mDB, a, values));
	QCOMPARE(values, EntryMeta::Values({{"Cast", "Three"}}));

	// the number belongs to another file by now
	QVERIFY(EntryMeta::write(mDB, {{a, folder, "was.jpg"}, {a, folder + 1000, "a.jpg"}, {a + 1000, folder, "a.jpg"}}, {{"Cast", {"Wrong"}, false}}, skipped));
	QCOMPARE(skipped, 3);
	QCOMPARE(count("SELECT count(*) FROM Meta WHERE value = 'Wrong'"), 0);

	count("DELETE FROM Entry WHERE filename = 'a.jpg'");
	QCOMPARE(count("SELECT count(*) FROM Meta"), 0);
}

void TestCatalog::ownDetailsOfMany()
{
	const EntryMeta::Values first = {{"Cast", "One"}, {"Year", "1984"}, {"Mood", "good"}}, second = {{"Year", "1984"}, {"Cast", "Two"}};
	const QList<EntryMeta::Field> common = EntryMeta::common({first, second});
	QCOMPARE(common.size(), 3);
	QCOMPARE(common.at(0).name, QString("Cast"));
	QVERIFY(common.at(0).varied && common.at(0).values.isEmpty());
	QCOMPARE(common.at(1).values, QStringList("1984"));
	QVERIFY(!common.at(1).varied);
	QVERIFY(common.at(2).varied);		// one of them has none

	// more than one portion
	QVERIFY(mDB->beginTransaction());
	const DataBase::Id folder = mDB->resolveFolderPath("CD", QString(), FolderRecord::FR_CD, true);
	count(QString("WITH RECURSIVE n (i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 1200) INSERT INTO Entry (filename, folder) SELECT i || '.jpg', %1 FROM n").arg(folder));
	QVERIFY(mDB->commit());
	QList<EntryRef> files;
	QSqlQuery		query = mDB->newQuery();
	QVERIFY(query.exec("SELECT id, folder, filename FROM Entry"));
	while(query.next()) files << EntryRef{query.value(0).toLongLong(), query.value(1).toLongLong(), query.value(2).toString()};
	query.finish();
	int skipped = 0;
	QVERIFY(EntryMeta::write(mDB, files, {{"Year", {"1990"}, false}}, skipped));
	QCOMPARE(count("SELECT count(*) FROM Meta WHERE name = 'Year' AND value = '1990'"), 1200);
}

void TestCatalog::ownDetailsStay()
{
	addPhoto("a.jpg");
	const DataBase::Id medium = scanSource();
	const EntryRef file{count("SELECT id FROM Entry"), count("SELECT folder FROM Entry"), "a.jpg"};
	int skipped = 0;
	QVERIFY(EntryMeta::write(mDB, {file}, {{"Place", {"Berlin"}, false}}, skipped));
	addPhoto("a.jpg", 7);		// changed
	QFile changed(mSource.filePath("a.jpg"));
	QVERIFY(changed.open(QIODevice::ReadWrite) && changed.setFileTime(QDateTime::currentDateTime().addDays(-3), QFileDevice::FileModificationTime));
	changed.close();
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	count("UPDATE Entry SET status = 5");
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(text("SELECT value FROM Meta"), QString("Berlin"));
}

void TestCatalog::readDetails()
{
	QVERIFY(TestFiles::write(mSource.filePath("a.jpg"), TestFiles::jpegWithMore(TestFiles::picture(1200, 800))));
	QVERIFY(scanSource() != 0);
	EntryDetail detail;
	QVERIFY(detail.load(mDB, count("SELECT id FROM Entry")));
	QCOMPARE(detail.extra.size(), 13);
	QCOMPARE(detail.extra.value("exposure"), QString("1/250"));
	const EntryMeta::Values values = detail.values(false);
	QCOMPARE(values.first(), EntryMeta::Value({"camera", "Kamera"}));
	QCOMPARE(values.size(), 14);
	const QStringList searched = EntryDetail::unpack(text("SELECT extra FROM Detail"));
	QVERIFY(searched.contains("Nikkor 50mm f/1.8") && !searched.contains("400"));

	for(const QString &field : EntryDetail::fields()) QVERIFY(EntryDetail::fieldTitle(field) != field);
	QCOMPARE(EntryDetail::shownName("#lens"), EntryDetail::fieldTitle("lens"));
	QCOMPARE(EntryDetail::shownName("#1"), QString("#1"));
	QCOMPARE(EntryDetail::text("exposure", "1/250"), QString("1/250 s"));
	QCOMPARE(EntryDetail::text("bias", "2"), QString("+2 EV"));
}

void TestCatalog::withoutSuffix()
{
	const auto write = [this](const QString &name, const QByteArray &data, int age) {
		QFile file(mSource.filePath(name));
		return file.open(QIODevice::WriteOnly) && (file.write(data) == data.size()) && file.flush() && file.setFileTime(QDateTime::currentDateTime().addDays(-age), QFileDevice::FileModificationTime);
	};
	QVERIFY(write("Bild", TestFiles::encoded(TestFiles::picture(300, 200), "PNG"), 9));
	QVERIFY(write("Text", "nur Text", 9));
	QVERIFY(write("a.iff", TestFiles::anim(20), 9));
	QVERIFY(write("mod.intro", TestFiles::module("Intro", {}), 9));

	// names only of those without a suffix
	const DataBase::Id medium = scanSource();
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 4);
	QCOMPARE(count("SELECT generictype FROM Entry WHERE filename = 'Bild'"), 0);
	QCOMPARE(count("SELECT generictype FROM Entry WHERE filename = 'a.iff'"), 3);
	QCOMPARE(count("SELECT generictype FROM Entry WHERE filename = 'mod.intro'"), 4);

	// from now on their content counts; the second time there is nothing left to do
	TypeSelection types = TypeSelection::all();
	types.setUnnamed(true);
	QVERIFY(TestFiles::selectTypes(*mDB, types));
	ScanJob::Summary summary;
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.unfinished, 2);
	QCOMPARE(count("SELECT generictype FROM Entry WHERE filename = 'Bild'"), 1);
	QCOMPARE(count("SELECT generictype FROM Entry WHERE filename = 'Text'"), 0);
	QCOMPARE(count("SELECT count(*) FROM Preview p JOIN Entry e ON e.id = p.entry WHERE filename = 'Bild'"), 2);
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.unfinished, 0);
	QCOMPARE(count("SELECT generictype FROM Entry WHERE filename = 'a.iff'"), 3);
	QCOMPARE(count("SELECT generictype FROM Entry WHERE filename = 'Bild'"), 1);

	// something else is in it now
	QVERIFY(write("Bild", TestFiles::module("Neu", {}), 5));
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT generictype FROM Entry WHERE filename = 'Bild'"), 4);
	QCOMPARE(count("SELECT count(*) FROM Preview p JOIN Entry e ON e.id = p.entry WHERE filename = 'Bild'"), 0);
	QCOMPARE(text("SELECT title FROM Detail d JOIN Entry e ON e.id = d.entry WHERE filename = 'Bild'"), QString("Neu"));
}

static QList<MediaPreview> framesOf(DataBase *db, DataBase::Id entry, qint64 *thumb = nullptr, QByteArray *thumbJpeg = nullptr)
{
	QList<MediaPreview> result;
	QSqlQuery			query = db->newQuery();

	ThumbnailRecord::prepareFullSelectQueryByEntry(query, entry);
	if(query.exec()) while(query.next()) {
		ThumbnailRecord record(db);
		record.setFromQuery(query);
		if(record.getPreview().kind == MediaPreview::Frame) result << record.getPreview();
		if((record.getPreview().kind == MediaPreview::Thumb) && (thumb != nullptr)) *thumb = record.getPreview().timeMs;
		if((record.getPreview().kind == MediaPreview::Thumb) && (thumbJpeg != nullptr)) *thumbJpeg = record.getPreview().jpeg;
	}
	return result;
}

static QList<qint64> timesOf(const QList<MediaPreview> &frames)
{
	QList<qint64> result;
	for(const MediaPreview &frame : frames) result << frame.timeMs;
	return result;
}

static bool replaceNow(DataBase *db, const EntryRef &file, const QList<qint64> &before, const QList<qint64> &keep, const QList<MediaPreview> &added, ThumbnailRecord::Outcome &outcome)
{
	return db->beginTransaction() && ThumbnailRecord::replaceFrames(db, file, before, keep, added, outcome) && db->commit();
}

void TestCatalog::editedFrames()
{
	QVERIFY(TestFiles::write(mSource.filePath("a.avi"), TestFiles::avi(320, 240, 700, 24)));
	const DataBase::Id medium = scanSource();
	const EntryRef	   file{count("SELECT id FROM Entry"), count("SELECT folder FROM Entry"), "a.avi"};
	const QList<MediaPreview> first = framesOf(mDB, file.id);
	QList<qint64>			  times = timesOf(first);
	QVERIFY(times.size() >= 8);

	// fewer, numbered without gaps
	ThumbnailRecord::Outcome outcome;
	QList<qint64> keep = {times.at(1), times.at(4), times.at(6)};
	QVERIFY(replaceNow(mDB, file, times, keep, {}, outcome));
	QCOMPARE(outcome, ThumbnailRecord::Replaced);
	QList<MediaPreview> now = framesOf(mDB, file.id);
	QCOMPARE(timesOf(now), keep);
	for(int i = 0; i < now.size(); i++) QCOMPARE(now.at(i).position, i);
	QCOMPARE(now.at(1).jpeg, first.at(4).jpeg);
	QCOMPARE(count("SELECT curated FROM Entry"), 1);
	QCOMPARE(count("SELECT count(*) FROM Preview WHERE kind = 0"), 1);

	// not what the catalog has any more, not this file, nothing left
	QVERIFY(replaceNow(mDB, file, times, {times.at(1)}, {}, outcome));
	QCOMPARE(outcome, ThumbnailRecord::Changed);
	QVERIFY(replaceNow(mDB, {file.id, file.folder, "b.avi"}, keep, {times.at(1)}, {}, outcome));
	QCOMPARE(outcome, ThumbnailRecord::Changed);
	QVERIFY(replaceNow(mDB, file, keep, {}, {}, outcome));
	QCOMPARE(outcome, ThumbnailRecord::Nothing);
	QCOMPARE(timesOf(framesOf(mDB, file.id)), keep);

	// one more, sorted by its time
	QVERIFY(replaceNow(mDB, file, keep, keep, {first.at(2)}, outcome));
	QCOMPARE(outcome, ThumbnailRecord::Replaced);
	QCOMPARE(timesOf(framesOf(mDB, file.id)), QList<qint64>({times.at(1), times.at(2), times.at(4), times.at(6)}));

	// the thumbnail that was chosen stays with its picture, and goes with it
	QVERIFY(ThumbnailRecord::chooseFrame(mDB, file.id, times.at(4)));
	keep = {times.at(1), times.at(4), times.at(6)};
	QVERIFY(replaceNow(mDB, file, timesOf(framesOf(mDB, file.id)), keep, {}, outcome));
	qint64 thumb = -1;
	framesOf(mDB, file.id, &thumb);
	QCOMPARE(thumb, times.at(4));
	QVERIFY(replaceNow(mDB, file, keep, {times.at(1), times.at(6)}, {}, outcome));
	framesOf(mDB, file.id, &thumb);
	QCOMPARE(thumb, 0);

	// reading again brings the same ones, whatever the settings are
	const QList<MediaPreview> chosen = framesOf(mDB, file.id);
	for(int i = 0; i < 2; i++) {
		count("UPDATE Entry SET status = 5");
		QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
		now = framesOf(mDB, file.id);
		QCOMPARE(timesOf(now), timesOf(chosen));
		QCOMPARE(now.at(0).jpeg, chosen.at(0).jpeg);
		QCOMPARE(count("SELECT status FROM Entry"), 0);
	}

	// the film cannot be read any more: they stay
	QVERIFY(TestFiles::write(mSource.filePath("a.avi"), QByteArray(50000, 'x')));
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT status FROM Entry"), 3);
	QCOMPARE(timesOf(framesOf(mDB, file.id)), timesOf(chosen));
}

void TestCatalog::framesEditedWhileReading()
{
	QVERIFY(TestFiles::write(mSource.filePath("a.avi"), TestFiles::avi(320, 240, 700, 24)));
	const DataBase::Id medium = scanSource();
	const EntryRef	   file{count("SELECT id FROM Entry"), count("SELECT folder FROM Entry"), "a.avi"};
	const QList<qint64> times = timesOf(framesOf(mDB, file.id));

	for(int round = 0; round < 2; round++) {
		count("UPDATE Entry SET status = 5");
		// comes in as soon as the job has begun with the file
		DataBase::Id working = 0;
		bool		 edited	 = false;
		ScanJob		 job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::KeepMissing; });
		QThread *other = QThread::create([&, id = file] {
			DataBase db;
			if(!db.init()) return;
			db.setFile(mFile);
			if(!db.open()) return;
			for(int i = 0; (i < 4000) && !edited; i++) {
				QSqlQuery query = db.newQuery();
				if(query.exec("SELECT id FROM Entry WHERE status = 2") && query.next()) {
					working = query.value(0).toLongLong();
					query.finish();
					QThread::msleep(15);		// it has looked at the pictures by now
					ThumbnailRecord::Outcome outcome;
					const QList<qint64> before = timesOf(framesOf(&db, id.id));
					edited = (before.size() > 1) && replaceNow(&db, id, before, before.mid(1), {}, outcome) && (outcome == ThumbnailRecord::Replaced);
					break;
				}
				query.finish();
				QThread::msleep(1);
			}
		});
		other->start();
		QCOMPARE(run(job), Job::Succeeded);
		other->wait();
		delete other;
		if(!edited) QSKIP("the job was faster");
		// whoever was first: what the user has done is still there
		const QList<qint64> now = timesOf(framesOf(mDB, file.id));
		QCOMPARE(now.size(), times.size() - 1 - round);
		QVERIFY(!now.contains(times.at(round)));
		QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
		QCOMPARE(timesOf(framesOf(mDB, file.id)), now);
		QCOMPARE(count("SELECT status FROM Entry"), 0);
	}
}

void TestCatalog::framesInSecret()
{
	const QString file = mDir->filePath("frames.thumbarium");
	QVERIFY(TestFiles::write(mSource.filePath("a.avi"), TestFiles::avi(320, 240, 300, 24)));
	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.create("password 1"));
	QVERIFY(TestFiles::selectTypes(db));
	ScanJob job(file, mSource.path(), "CD", FolderRecord::FR_CD);
	QCOMPARE(run(job), Job::Succeeded);
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("SELECT id, folder FROM Entry") && query.next());
	const EntryRef entry{query.value(0).toLongLong(), query.value(1).toLongLong(), "a.avi"};
	query.finish();
	const QList<MediaPreview> before = framesOf(&db, entry.id);
	ThumbnailRecord::Outcome  outcome;
	QVERIFY(replaceNow(&db, entry, timesOf(before), timesOf(before).mid(3), {}, outcome));
	const QList<MediaPreview> after = framesOf(&db, entry.id);
	QCOMPARE(after.size(), before.size() - 3);
	for(int i = 0; i < after.size(); i++) QCOMPARE(after.at(i).jpeg, before.at(i + 3).jpeg);		// opened in their new places
	QByteArray thumb;
	framesOf(&db, entry.id, nullptr, &thumb);
	QVERIFY(!QImage::fromData(thumb).isNull());
}

static QList<OriginalJob::File> originals(DataBase *db, const QString &where = "1");

void TestCatalog::markOfMedium()
{
	const QString name = ".thumbarium-id", number = MediumRecord::newMark();
	QVERIFY(MediumRecord::readMark(mSource.path(), name).isEmpty());
	QVERIFY(MediumRecord::writeMark(mSource.path(), name, number));
	QCOMPARE(MediumRecord::readMark(mSource.path(), name), number);
	QVERIFY(QFileInfo(mSource.filePath(name)).isHidden());
	QVERIFY(!MediumRecord::writeMark(mSource.path(), name, MediumRecord::newMark()));		// never replaces
	QCOMPARE(MediumRecord::readMark(mSource.path(), name), number);
	QVERIFY(TestFiles::write(mSource.filePath("mine.txt"), "something else"));
	QVERIFY(MediumRecord::readMark(mSource.path(), "mine.txt").isEmpty());
	QVERIFY(!MediumRecord::writeMark(mSource.path(), "mine.txt", number) && !MediumRecord::removeMark(mSource.path(), "mine.txt"));
	QVERIFY(mSource.exists("mine.txt"));

	const auto medium = [](const QString &mark, const QString &serial, bool network) {
		MediumRecord record;
		if(!network) record.serials[MediumRecord::thisSystem()] = serial;		// as fromPath() does
		record.network = network;
		record.size	   = 1000;
		record.setMark("id", mark);
		return record;
	};
	const MediumRecord disk = medium("a", "1111", false);
	QCOMPARE(disk.match(medium("a", "9999", true)), MediumRecord::Same);		// now at a server, 9999 is the share
	QCOMPARE(medium("a", "9999", true).match(disk), MediumRecord::Same);		// and back
	QCOMPARE(disk.match(medium("b", "1111", true)), MediumRecord::Different);	// another disk behind the share
	QCOMPARE(disk.match(medium("", "1111", true)), MediumRecord::Unsure);
	QCOMPARE(disk.match(medium("", "1111", false)), MediumRecord::Unsure);		// lost, or a folder above it
	QCOMPARE(disk.match(medium("a", "2222", false)), MediumRecord::Different);	// a copy with all files
	QCOMPARE(medium("a", "9999", true).match(medium("b", "9999", true)), MediumRecord::Different);
}

void TestCatalog::markInScan()
{
	if(!knownVolume()) QSKIP("this volume has no number");
	const QString name = ".thumbarium-id";
	const auto	  marks = [this](CatalogSettings::Marks value) {
		mDB->getSettings()->setMarks(value);
		return mDB->getSettings()->save(mDB);
	};
	addPhoto("a.jpg");
	QVERIFY(marks(CatalogSettings::NeededMarks));
	const DataBase::Id medium = scanSource();
	QVERIFY(!mSource.exists(name));		// this drive has a number

	QVERIFY(marks(CatalogSettings::AllMarks));
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	const QString number = MediumRecord::readMark(mSource.path(), name);
	QVERIFY(!number.isEmpty());
	QCOMPARE(text("SELECT mark FROM Medium"), number);
	QCOMPARE(text("SELECT markname FROM Medium"), name);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 1);		// the file itself is not in the catalog

	// lost: the same one again. Another name in the settings changes nothing for this medium.
	QVERIFY(MediumRecord::removeMark(mSource.path(), name));
	mDB->getSettings()->setMarkName("other");
	QVERIFY(marks(CatalogSettings::NeededMarks));
	int		   asked   = 0;
	const auto refresh = [&](ScanJob::LostMark answer) {
		ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::KeepMissing; });
		job.setLostMark([&asked, answer](bool) { asked++; return answer; });
		return run(job);
	};
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);		// nobody to ask: nothing is written
	QVERIFY(!mSource.exists(name));
	QCOMPARE(text("SELECT mark FROM Medium"), number);
	addPhoto("new.jpg");
	QCOMPARE(refresh(ScanJob::StopRefresh), Job::Cancelled);
	QVERIFY(!mSource.exists(name));
	QCOMPARE(count("SELECT count(*) FROM Entry"), 1);
	QCOMPARE(refresh(ScanJob::SameMedium), Job::Succeeded);
	QCOMPARE(asked, 2);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 2);
	QCOMPARE(MediumRecord::readMark(mSource.path(), name), number);
	QVERIFY(!mSource.exists("other"));
	QCOMPARE(refresh(ScanJob::StopRefresh), Job::Succeeded);		// it is there, no question
	QCOMPARE(asked, 2);
	mDB->getSettings()->setMarkName(name);
	QVERIFY(marks(CatalogSettings::AllMarks));

	// everything was copied, with the file: the copy is a medium of its own
	const QString copy = mDir->filePath("copy");
	QVERIFY(QDir().mkpath(copy));
	QVERIFY(QFile::copy(mSource.filePath("a.jpg"), copy + "/a.jpg") && QFile::copy(mSource.filePath(name), copy + '/' + name));
	ScanJob job(mFile, copy, "Kopie", FolderRecord::FR_HDD);
	QCOMPARE(run(job), Job::Succeeded);
	QVERIFY(!MediumRecord::readMark(copy, name).isEmpty() && (MediumRecord::readMark(copy, name) != number));
	QCOMPARE(MediumRecord::readMark(mSource.path(), name), number);
	QCOMPARE(count("SELECT count(DISTINCT mark) FROM Medium"), 2);

	// another disk is chosen by hand for a known medium
	QVERIFY(MediumRecord::removeMark(copy, name) && MediumRecord::writeMark(copy, name, MediumRecord::newMark()));
	QVERIFY(QFile::copy(mSource.filePath("new.jpg"), copy + "/new.jpg"));
	for(const ScanJob::LostMark answer : {ScanJob::StopRefresh, ScanJob::OtherMedium}) {
		bool	other = false;
		ScanJob chosen(mFile, copy, medium, [](const ScanJob::Summary &) { return ScanJob::KeepMissing; });
		chosen.setAnyVolume(true);
		chosen.setLostMark([&other, answer](bool found) { other = found; return answer; });
		QCOMPARE(run(chosen), (answer == ScanJob::StopRefresh) ? Job::Cancelled : Job::Succeeded);
		QVERIFY(other);
		QCOMPARE(text(QString("SELECT mark FROM Medium WHERE folder = %1").arg(medium)) == number, answer == ScanJob::StopRefresh);
	}
}

// A folder on a network drive: on Windows in the share it has for its own drives, on other
// systems in the folder THUMBARIUM_SHARE, which has to be on one. Empty if there is none.
static QString shareOf(const QString &local)
{
#ifdef Q_OS_WIN
	const QString path = QDir::fromNativeSeparators(local), share = "//localhost/" + path.left(1) + "$" + path.mid(2);
#else
	Q_UNUSED(local)
	const QString base = qEnvironmentVariable("THUMBARIUM_SHARE");
	if(base.isEmpty()) return QString();
	const QString share = QDir(base).filePath("thumbarium-test-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
	if(!QDir().mkpath(share)) return QString();
#endif
	return QDir(share).exists() ? share : QString();
}

// what shareOf made
static auto removedAtEnd(const QString &share)
{
	return qScopeGuard([share] {
#ifdef Q_OS_WIN
		Q_UNUSED(share)
#else
		if(!share.isEmpty()) QDir(share).removeRecursively();
#endif
	});
}

void TestCatalog::networkDrive()
{
	const QString share = shareOf(mSource.absolutePath());
	if(share.isEmpty()) QSKIP("no share to try it with");
	const auto end = removedAtEnd(share);
#ifndef Q_OS_WIN
	mSource.setPath(share);
#endif
	QVERIFY(Drive::isNetwork(share));
	addPhoto("a.jpg");
	addPhoto("b.jpg");
	mDB->getSettings()->setMarks(CatalogSettings::NeededMarks);
	QVERIFY(mDB->getSettings()->save(mDB));
	ScanJob scan(mFile, share, "NAS", FolderRecord::FR_NETWORK);
	QCOMPARE(run(scan), Job::Succeeded);
	QVERIFY(!text("SELECT mark FROM Medium").isEmpty());
	QCOMPARE(text("SELECT ifnull(serialwindows, '') || ifnull(serialmacos, '') || ifnull(seriallinux, '') FROM Medium"), QString());
	OriginalJob rename(mFile, OriginalJob::Rename, originals(mDB, "filename = 'a.jpg'"), "c.jpg");
	QCOMPARE(run(rename), Job::Succeeded);
	QCOMPARE(rename.problems(), QStringList());
	QVERIFY(mSource.exists("c.jpg"));

	// another disk is behind the same share now
	const QString name = ".thumbarium-id", number = MediumRecord::readMark(mSource.path(), name);
	QVERIFY(MediumRecord::removeMark(mSource.path(), name));
	OriginalJob none(mFile, OriginalJob::Delete, originals(mDB));
	QCOMPARE(run(none), Job::Succeeded);
	QCOMPARE(none.problems().size(), 2);
	QVERIFY(MediumRecord::writeMark(mSource.path(), name, MediumRecord::newMark()));
	OriginalJob other(mFile, OriginalJob::Delete, originals(mDB));
	QCOMPARE(run(other), Job::Succeeded);
	QCOMPARE(other.problems().size(), 2);
	QCOMPARE(mSource.entryList(QDir::Files).size(), 2);

	// no recycle bin there: asks, and deletes only then
	QVERIFY(MediumRecord::removeMark(mSource.path(), name) && MediumRecord::writeMark(mSource.path(), name, number));
	OriginalJob trash(mFile, OriginalJob::Trash, originals(mDB, "filename = 'c.jpg'"));
	QCOMPARE(run(trash), Job::Succeeded);
	QCOMPARE(trash.withoutTrash().size(), 1);
	QVERIFY(mSource.exists("c.jpg"));
	OriginalJob gone(mFile, OriginalJob::Delete, trash.withoutTrash());
	QCOMPARE(run(gone), Job::Succeeded);
	QCOMPARE(gone.done(), 1);
	QVERIFY(!mSource.exists("c.jpg") && mSource.exists("b.jpg"));
}

// Disks are exchanged by renaming folders
void TestCatalog::otherDiskAtShare()
{
	const QString base = shareOf(mDir->path());
	if(base.isEmpty()) QSKIP("no share to try it with");
	const auto end = removedAtEnd(base);
#ifdef Q_OS_WIN
	const QDir	  disks(mDir->path());
#else
	const QDir	  disks(base);
#endif
	const QString name = ".thumbarium-id", share = base + "/disk";
	const QString disk = disks.filePath("disk"), other = disks.filePath("other"), away = disks.filePath("away");
	const auto exchange = [&] { return QDir().rename(disk, away) && QDir().rename(other, disk) && QDir().rename(away, other); };
	const auto copy = [&](bool withMark) {
		if(!QDir(other).removeRecursively() || !QDir().mkpath(other)) return false;
		for(const char *file : {"a.jpg", "b.jpg"}) {
			if(!QFile::copy(disk + '/' + file, other + '/' + file)) return false;
		}
		return !withMark || QFile::copy(disk + '/' + name, other + '/' + name);
	};
	const auto refused = [&](const QString &where) {
		OriginalJob job(mFile, OriginalJob::Delete, originals(mDB, where));
		return (run(job) == Job::Succeeded) && (job.done() == 0) && !job.problems().isEmpty();
	};
	const auto refresh = [&](DataBase::Id medium) {
		ScanJob job(mFile, share, medium, [](const ScanJob::Summary &) { return ScanJob::KeepMissing; });
		job.setLostMark([](bool) { return ScanJob::OtherMedium; });
		return run(job);
	};
	QVERIFY(QDir().mkpath(disk));
	for(int i = 0; i < 2; i++) QVERIFY(TestFiles::write(disk + (i ? "/b.jpg" : "/a.jpg"), TestFiles::encoded(TestFiles::picture(400, 300, i), "JPG")));
	mDB->getSettings()->setMarks(CatalogSettings::AllMarks);
	QVERIFY(mDB->getSettings()->save(mDB));
	ScanJob first(mFile, share, "A", FolderRecord::FR_NETWORK);
	QCOMPARE(run(first), Job::Succeeded);
	const QString number = MediumRecord::readMark(disk, name);
	QVERIFY(!number.isEmpty());

	// a copy with the file at the same share: nobody can tell, so neither is touched
	QVERIFY(copy(true) && exchange());
	ScanJob second(mFile, share, "B", FolderRecord::FR_NETWORK);
	QCOMPARE(run(second), Job::Succeeded);
	const QString ofA = QString("folder = %1").arg(first.medium()), ofB = QString("folder = %1").arg(second.medium());
	QVERIFY(refused(ofA) && refused(ofB));
	// as the message says: without the file the copy gets its own
	QVERIFY(MediumRecord::removeMark(disk, name));
	QVERIFY(refused(ofB));
	QCOMPARE(refresh(second.medium()), Job::Succeeded);
	const QString fresh = MediumRecord::readMark(disk, name);
	QVERIFY(!fresh.isEmpty() && (fresh != number));
	QVERIFY(refused(ofA));
	QVERIFY(exchange());
	QVERIFY(refused(ofB));
	QCOMPARE(MediumRecord::readMark(disk, name), number);

	// never without the file, whatever the settings say; the number stays known
	mDB->getSettings()->setMarks(CatalogSettings::NoMarks);
	QVERIFY(mDB->getSettings()->save(mDB));
	QVERIFY(MediumRecord::removeMark(disk, name));
	QCOMPARE(refresh(first.medium()), Job::Succeeded);
	QVERIFY(!QFileInfo::exists(disk + '/' + name));
	QCOMPARE(text(QString("SELECT mark FROM Medium WHERE folder = %1").arg(first.medium())), number);
	QVERIFY(refused(ofA));
	QVERIFY(QFileInfo::exists(disk + "/a.jpg") && QFileInfo::exists(other + "/a.jpg"));

	// the same folder in two ways is no copy, its file stays
	QVERIFY(MediumRecord::writeMark(disk, name, number));
	mDB->getSettings()->setMarks(CatalogSettings::AllMarks);
	QVERIFY(mDB->getSettings()->save(mDB));
	ScanJob local(mFile, disk, "C", FolderRecord::FR_HDD);
	QCOMPARE(run(local), Job::Succeeded);
	QCOMPARE(MediumRecord::readMark(disk, name), number);
	QVERIFY(QDir(disk).entryList({".thumbarium-*.part"}, QDir::Files | QDir::Hidden).isEmpty());
}

void TestCatalog::markAndUserFile()
{
	addPhoto("a.jpg");
	addPhoto("b.jpg");
	const QByteArray before = TestFiles::encoded(TestFiles::picture(400, 300, 0), "JPG");
	mDB->getSettings()->setMarks(CatalogSettings::AllMarks);
	mDB->getSettings()->setMarkName("a.jpg");
	QVERIFY(mDB->getSettings()->save(mDB));
	QVERIFY(scanSource() != 0);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 2);
	QFile file(mSource.filePath("a.jpg"));
	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), before);

	// the root of a drive is not the medium only because its number is the same
	MediumRecord record;
	QVERIFY(record.load(mDB, count("SELECT folder FROM Medium")));
	record.path	   = mDir->filePath("gone");
	record.subPath = ".";
	record.setMark(".thumbarium-id", MediumRecord::newMark());
	const QList<MediumRecord::Place> places = record.locate();
	for(const MediumRecord::Place &place : places) QVERIFY(place.match != MediumRecord::Same);
}

void TestCatalog::fileNames()
{
	for(const char *name : {"a.jpg", "Bild (2).jpg", "\xc3\x9c" "bung.txt", ".hidden", "com10.txt", "console.txt", "a..b"}) QVERIFY2(OriginalFile::nameProblem(QString::fromUtf8(name)).isEmpty(), name);
	for(const char *name : {"", "  ", ".", "..", "a/b", "a\\b", "a:b", "a?", "a*", "a\"b", "a<b", "a|b", "a\nb", "a.", "a ", "con", "CON.txt", "nul .x", "Lpt1.jpg"}) QVERIFY2(!OriginalFile::nameProblem(QString::fromUtf8(name)).isEmpty(), name);
	QVERIFY(!OriginalFile::nameProblem(QString(256, 'a')).isEmpty());
	QVERIFY(!OriginalFile::nameProblem(QString(200, QChar(0xe4))).isEmpty());		// 400 bytes
}

void TestCatalog::neverReplaces()
{
	const QString a = mSource.filePath("a.txt"), b = mSource.filePath("b.txt");
	QVERIFY(TestFiles::write(a, "a"));
	QVERIFY(TestFiles::write(b, "b"));
	QString error;
	QVERIFY(!OriginalFile::rename(a, b, error));
	QVERIFY(!error.isEmpty());
	QVERIFY(mSource.mkdir("folder"));
	QVERIFY(!OriginalFile::rename(a, mSource.filePath("folder"), error));
	QVERIFY(!OriginalFile::rename(mSource.filePath("none"), mSource.filePath("new"), error));
	QVERIFY(OriginalFile::rename(a, mSource.filePath("A.TXT"), error));		// only the spelling
	QVERIFY(mSource.entryList(QDir::Files).contains("A.TXT"));
	QCOMPARE(mSource.entryList(QDir::Files).size(), 2);
}

static QList<OriginalJob::File> originals(DataBase *db, const QString &where)
{
	QList<OriginalJob::File> result;
	QSqlQuery				 query = db->newQuery();

	if(query.exec("SELECT id, folder, filename, filesize, mtime FROM Entry WHERE " + where + " ORDER BY filename")) {
		while(query.next()) result << OriginalJob::File{{query.value(0).toLongLong(), query.value(1).toLongLong(), query.value(2).toString()}, query.value(3).toLongLong(), query.value(4).toLongLong()};
	}
	return result;
}

void TestCatalog::renameOriginal()
{
	if(!knownVolume()) QSKIP("this volume has no number");
	addPhoto("Urlaub/a.jpg");
	addPhoto("Urlaub/b.jpg");
	const DataBase::Id medium = scanSource();
	const int previews = count("SELECT count(*) FROM Preview");
	const auto rename = [this](const QString &from, const QString &to) {
		OriginalJob job(mFile, OriginalJob::Rename, originals(mDB, "filename = '" + from + "'"), to);
		const Job::Result result = run(job);
		return (result == Job::Succeeded) ? job.problems() : QStringList("failed " + job.errorText());
	};

	QCOMPARE(rename("a.jpg", "Strand.jpg"), QStringList());
	QVERIFY(mSource.exists("Urlaub/Strand.jpg") && !mSource.exists("Urlaub/a.jpg"));
	QCOMPARE(text("SELECT group_concat(filename) FROM (SELECT filename FROM Entry ORDER BY filename)"), QString("Strand.jpg,b.jpg"));
	QCOMPARE(count("SELECT count(*) FROM Preview"), previews);
	QCOMPARE(rename("Strand.jpg", "strand.jpg"), QStringList());
	QVERIFY(QDir(mSource.filePath("Urlaub")).entryList(QDir::Files).contains("strand.jpg"));

	// taken, on the disk or only in the catalog
	QVERIFY(!rename("strand.jpg", "b.jpg").isEmpty());
	QVERIFY(TestFiles::write(mSource.filePath("Urlaub/c.jpg"), "c"));
	QVERIFY(!rename("strand.jpg", "c.jpg").isEmpty());
	QVERIFY(QFile::remove(mSource.filePath("Urlaub/b.jpg")));
	QVERIFY(!rename("strand.jpg", "b.jpg").isEmpty());
	QVERIFY(!rename("strand.jpg", "a/b.jpg").isEmpty());
	QVERIFY(mSource.exists("Urlaub/strand.jpg"));
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE filename = 'strand.jpg'"), 1);
	QFile c(mSource.filePath("Urlaub/c.jpg"));
	QVERIFY(c.open(QIODevice::ReadOnly));
	QCOMPARE(c.readAll(), QByteArray("c"));
	c.close();

	// another suffix: read again, or not at all
	QCOMPARE(rename("strand.jpg", "strand.jpeg"), QStringList());
	QCOMPARE(count("SELECT status FROM Entry WHERE filename = 'strand.jpeg'"), 5);
	QCOMPARE(rename("strand.jpeg", "strand.qqq"), QStringList());
	QCOMPARE(count("SELECT status + generictype FROM Entry WHERE filename = 'strand.qqq'"), 0);
	QCOMPARE(count("SELECT count(*) FROM Preview p JOIN Entry e ON e.id = p.entry WHERE e.filename = 'strand.qqq'"), 0);
	QCOMPARE(rename("strand.qqq", "strand.jpg"), QStringList());
	QCOMPARE(refreshAll(medium, ScanJob::RemoveMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Preview p JOIN Entry e ON e.id = p.entry WHERE e.filename = 'strand.jpg'"), 2);
}

void TestCatalog::copyOriginals()
{
	if(!knownVolume()) QSKIP("this volume has no number");
	addPhoto("a.jpg");
	QVERIFY(TestFiles::write(mSource.filePath("b.txt"), QByteArray(3000000, 'b')));
	QVERIFY(TestFiles::write(mSource.filePath("leer.txt"), ""));
	{
		QFile file(mSource.filePath("a.jpg"));
		QVERIFY(file.open(QIODevice::ReadWrite));
		QVERIFY(file.setFileTime(QDateTime(QDate(2011, 2, 3), QTime(4, 5, 6)), QFileDevice::FileModificationTime));
	}
	QVERIFY(scanSource() != 0);
	const QStringList before = state();
	QTemporaryDir	  target;
	const QDir		  to(target.path());
	QVERIFY(TestFiles::write(to.filePath("a.jpg"), "mine"));

	OriginalJob job(mFile, OriginalJob::Copy, originals(mDB), target.path());
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(job.problems(), QStringList());
	QCOMPARE(job.done(), 3);
	const auto listed = [&to] {
		QStringList names = to.entryList(QDir::Files | QDir::Hidden, QDir::Name);
		names.removeIf([](const QString &name) { return name.startsWith("._"); });		// of macOS on exFAT
		return names;
	};
	QCOMPARE(listed(), QStringList({"a (2).jpg", "a.jpg", "b.txt", "leer.txt"}));
	QCOMPARE(QFileInfo(to.filePath("a.jpg")).size(), 4);
	QCOMPARE(QFileInfo(to.filePath("a (2).jpg")).lastModified(), QDateTime(QDate(2011, 2, 3), QTime(4, 5, 6)));
	QCOMPARE(QFileInfo(to.filePath("b.txt")).size(), 3000000);
	QCOMPARE(state(), before);

	// a name so long that the number has to replace a part of it
	const QString longName = QString(251, 'x') + ".txt";
	if(TestFiles::write(mSource.filePath(longName), "x") && TestFiles::write(to.filePath(longName), "y")) {
		QString problem;
		const QString name = OriginalFile::copy(mSource.filePath(longName), target.path(), [] { return false; }, [](qint64) {}, problem);
		QVERIFY2(name.endsWith(" (2).txt") && (name.size() == 255), qPrintable(problem));
		QVERIFY(QFile::remove(to.filePath(name)) && QFile::remove(to.filePath(longName)));
	}

	// stopped in the middle: nothing half is left
	QString error;
	int		calls = 0;
	QVERIFY(OriginalFile::copy(mSource.filePath("b.txt"), target.path(), [&calls] { return ++calls > 2; }, [](qint64) {}, error).isEmpty());
	QVERIFY(error.isEmpty());
	QCOMPARE(listed().size(), 4);

	OriginalJob nowhere(mFile, OriginalJob::Copy, originals(mDB), to.filePath("none"));
	QCOMPARE(run(nowhere), Job::Succeeded);
	QCOMPARE(nowhere.problems().size(), 3);
}

void TestCatalog::deleteOriginals()
{
	if(!knownVolume()) QSKIP("this volume has no number");
	for(const char *name : {"a.jpg", "b.jpg", "c.jpg"}) addPhoto(name);
	QVERIFY(scanSource() != 0);
	count("INSERT INTO Meta (entry, position, name, value) SELECT id, 0, 'x', 'y' FROM Entry");

	OriginalJob job(mFile, OriginalJob::Delete, originals(mDB, "filename <> 'b.jpg'"));
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(job.problems(), QStringList());
	QCOMPARE(mSource.entryList(QDir::Files), QStringList("b.jpg"));
	QCOMPARE(text("SELECT group_concat(filename) FROM Entry"), QString("b.jpg"));
	QCOMPARE(count("SELECT count(DISTINCT entry) FROM Preview"), 1);
	QCOMPARE(count("SELECT count(*) FROM Meta"), 1);
}

// The only test that uses the bin of the system; it takes its file out again
void TestCatalog::trashOriginal()
{
	const QString name = "thumbarium-test-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".txt";
	const QString path = mSource.filePath(name);
	QVERIFY(TestFiles::write(path, "x"));
	QHash<QString, qint64> rooms;
	if(!OriginalFile::hasTrash(path, 1, rooms)) QSKIP("no recycle bin here");
#ifdef Q_OS_WIN
	QVERIFY(!OriginalFile::hasTrash(path, Q_INT64_C(1) << 60, rooms));		// larger than the bin
	QCOMPARE(rooms.size(), 1);
	const qint64 half = rooms.constBegin().value() / 2 + 1;
	QVERIFY(OriginalFile::hasTrash(path, half, rooms));
	QVERIFY(!OriginalFile::hasTrash(path, half, rooms));		// all together count
#endif
	QString where;
	if(!QFile::moveToTrash(path, &where)) QSKIP("no recycle bin here");
	QVERIFY(!QFileInfo::exists(path));
	if(where.isEmpty()) return;
	QVERIFY(QFileInfo::exists(where));
	QVERIFY(QFile::remove(where));
	const QFileInfo info(where);		// and what Windows and Linux note about it
	if(info.fileName().startsWith("$R")) QFile::remove(info.dir().filePath("$I" + info.fileName().mid(2)));
	else if(info.dir().dirName() == "files") QFile::remove(QFileInfo(info.path()).dir().filePath("info/" + info.fileName() + ".trashinfo"));
}

void TestCatalog::onlyTheRightOriginal()
{
	if(!knownVolume()) QSKIP("this volume has no number");
	for(const char *name : {"a.jpg", "b.jpg", "c.jpg"}) addPhoto(name);
	QVERIFY(scanSource() != 0);
	const auto left = [this](const QList<OriginalJob::File> &files) {
		for(OriginalJob::Action action : {OriginalJob::Delete, OriginalJob::Trash, OriginalJob::Rename}) {
			OriginalJob job(mFile, action, files, "neu.jpg");
			if((run(job) != Job::Succeeded) || (job.problems().size() != files.size()) || (job.done() != 0) || !job.withoutTrash().isEmpty()) return false;
		}
		return mSource.entryList(QDir::Files).size() == 3;
	};

	// another file has the number now
	QList<OriginalJob::File> wrong = originals(mDB, "filename = 'a.jpg'");
	wrong[0].ref.id = originals(mDB, "filename = 'b.jpg'").constFirst().ref.id;
	QVERIFY(left(wrong));
	wrong = originals(mDB, "filename = 'a.jpg'");
	wrong[0].size++;
	QVERIFY(left(wrong));

	// it has changed on the disk
	QVERIFY(TestFiles::write(mSource.filePath("c.jpg"), "something new"));
	QVERIFY(left(originals(mDB, "filename = 'c.jpg'")));

	// moved by whole hours: only with the same content
	const auto shift = [this](const QString &name) {
		QFile file(mSource.filePath(name));
		return file.open(QIODevice::ReadWrite) && file.setFileTime(file.fileTime(QFileDevice::FileModificationTime).addSecs(3 * 3600), QFileDevice::FileModificationTime);
	};
	{
		QFile file(mSource.filePath("b.jpg"));
		QVERIFY(file.open(QIODevice::ReadWrite) && file.seek(300) && (file.write("changed") == 7));
		QVERIFY(file.setFileTime(QDateTime::fromSecsSinceEpoch(count("SELECT mtime FROM Entry WHERE filename = 'b.jpg'")), QFileDevice::FileModificationTime));
	}
	QVERIFY(shift("b.jpg") && shift("a.jpg"));
	QVERIFY(left(originals(mDB, "filename = 'b.jpg'")));
	OriginalJob moved(mFile, OriginalJob::Rename, originals(mDB, "filename = 'a.jpg'"), "A.jpg");
	QCOMPARE(run(moved), Job::Succeeded);
	QCOMPARE(moved.problems(), QStringList());
	OriginalJob back(mFile, OriginalJob::Rename, originals(mDB, "filename = 'A.jpg'"), "a.jpg");
	QCOMPARE(run(back), Job::Succeeded);

	// the medium is another one, has no number, or is not known
	const QString serial = QStringList({"serialwindows", "serialmacos", "seriallinux"}).at(MediumRecord::thisSystem());
	const QString real	 = text("SELECT " + serial + " FROM Medium");
	count("UPDATE Medium SET " + serial + " = '1234ABCD'");
	QVERIFY(left(originals(mDB, "filename = 'a.jpg'")));
	count("UPDATE Medium SET " + serial + " = ''");
	QVERIFY(left(originals(mDB, "filename = 'a.jpg'")));
	count("UPDATE Medium SET " + serial + " = '" + real + "'");
	OriginalJob job(mFile, OriginalJob::Delete, originals(mDB, "filename = 'a.jpg'"));
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(job.done(), 1);
	count("DELETE FROM Medium");
	OriginalJob unknown(mFile, OriginalJob::Delete, originals(mDB, "filename = 'b.jpg'"));
	QCOMPARE(run(unknown), Job::Succeeded);
	QCOMPARE(unknown.problems().size(), 1);
	QVERIFY(mSource.exists("b.jpg"));
}

#ifdef Q_OS_WIN
// Possible on disks of other systems: Windows finds "a.txt" for "a.txt."
void TestCatalog::dotAtTheEnd()
{
	if(!knownVolume()) QSKIP("this volume has no number");
	const QString other = "\\\\?\\" + QDir::toNativeSeparators(mSource.filePath("a.txt."));
	QVERIFY(TestFiles::write(mSource.filePath("a.txt"), "one"));
	const HANDLE file = CreateFileW(reinterpret_cast<const wchar_t *>(other.utf16()), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
	QVERIFY(file != INVALID_HANDLE_VALUE);
	DWORD written = 0;
	WriteFile(file, "two", 3, &written, nullptr);
	CloseHandle(file);
	QVERIFY(scanSource() != 0);
	const bool listed = (count("SELECT count(*) FROM Entry WHERE filename = 'a.txt.'") == 1);
	OriginalJob job(mFile, OriginalJob::Delete, originals(mDB, "filename = 'a.txt.'"));
	const Job::Result result = run(job);
	const bool		  left	 = mSource.exists("a.txt");
	QVERIFY(DeleteFileW(reinterpret_cast<const wchar_t *>(other.utf16())));		// or the folder cannot be removed
	QVERIFY(listed && left);
	QCOMPARE(result, Job::Succeeded);
	QCOMPARE(job.problems().size(), 1);

	for(const char *bad : {"a.", "a..", "a. ", "a .", "a./b.jpg", "a. /b.jpg"}) QVERIFY2(!FolderListing::isReachable(bad), bad);
	for(const char *good : {"a", "a ", "a /b.jpg", ".a", "../a", "./a", "C:/x/a.txt"}) QVERIFY2(FolderListing::isReachable(good), good);
}

// ... but it opens "a.jpg " and what is in "Urlaub "
void TestCatalog::spaceAtTheEnd()
{
	if(!knownVolume()) QSKIP("this volume has no number");
	const QString	 root	= "\\\\?\\" + QDir::toNativeSeparators(mSource.path());
	const QString	 folder = root + "\\Urlaub ", path = folder + "\\a.jpg";
	const QByteArray data	= TestFiles::encoded(TestFiles::picture(300, 200), "JPG");
	QVERIFY(CreateDirectoryW(reinterpret_cast<const wchar_t *>(folder.utf16()), nullptr));
	const HANDLE file = CreateFileW(reinterpret_cast<const wchar_t *>(path.utf16()), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
	DWORD		 written = 0;
	WriteFile(file, data.constData(), static_cast<DWORD>(data.size()), &written, nullptr);
	CloseHandle(file);
	const bool scanned = (scanSource() != 0);
	const int  read	   = count("SELECT count(*) FROM Entry e JOIN Preview p ON p.entry = e.id WHERE e.status = 0 AND p.kind = 0");
	OriginalJob job(mFile, OriginalJob::Delete, originals(mDB));
	run(job);
	const bool gone = (GetFileAttributesW(reinterpret_cast<const wchar_t *>(path.utf16())) == INVALID_FILE_ATTRIBUTES);
	DeleteFileW(reinterpret_cast<const wchar_t *>(path.utf16()));
	RemoveDirectoryW(reinterpret_cast<const wchar_t *>(folder.utf16()));
	QVERIFY(scanned && gone);
	QCOMPARE(read, 1);
	QCOMPARE(job.problems(), QStringList());
}

// It is only open: not a reason to offer to delete it for good
void TestCatalog::fileInUse()
{
	if(!knownVolume()) QSKIP("this volume has no number");
	const QString path = mSource.filePath("a.txt");
	QVERIFY(TestFiles::write(path, "one"));
	QVERIFY(scanSource() != 0);
	QHash<QString, qint64> rooms;
	if(!OriginalFile::hasTrash(path, 3, rooms)) QSKIP("no recycle bin here");
	const HANDLE file = CreateFileW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(path).utf16()), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
	QVERIFY(file != INVALID_HANDLE_VALUE);
	OriginalJob job(mFile, OriginalJob::Trash, originals(mDB));
	const Job::Result result = run(job);
	CloseHandle(file);
	QCOMPARE(result, Job::Succeeded);
	QVERIFY(QFileInfo::exists(path));
	QCOMPARE(job.withoutTrash().size(), 0);
	QCOMPARE(job.problems().size(), 1);
}
#endif

void TestCatalog::nothingByDefault()
{
	addPhoto("a.jpg");
	QVERIFY(TestFiles::selectTypes(*mDB, TypeSelection()));
	ScanJob job(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	QCOMPARE(run(job), Job::Failed);
	QVERIFY2(job.errorText().contains("No file types"), qPrintable(job.errorText()));
	QCOMPARE(count("SELECT count(*) FROM Folder"), 0);

	const TypeSelection text = TypeSelection::fromText("jpg ISO * ?");
	QCOMPARE(TypeSelection::fromText(text.toText()), text);
	QVERIFY(text.contains("a.iso") && text.contains("a.JPG") && text.contains("README") && text.contains("x.unknown"));
	QVERIFY(!text.contains("a.png"));
	QVERIFY(text.reads("README") && text.reads("a.jpg") && !text.reads("a.iso"));
}

void TestCatalog::twoCatalogsFromOneFolder()
{
	addPhoto("both/a.jpg");
	addPhoto("photos/deep/b.png");
	QVERIFY(TestFiles::write(mSource.filePath("both/a.avi"), TestFiles::avi(320, 240, 50, 5)));
	QVERIFY(mSource.mkpath("films/deep"));
	QVERIFY(TestFiles::write(mSource.filePath("films/deep/b.avi"), TestFiles::avi(320, 240, 50, 5)));
	QVERIFY(TestFiles::write(mSource.filePath("both/readme.txt"), "x"));

	const auto names = [this](const QString &sql) {
		QStringList result;
		QSqlQuery	query = mDB->newQuery();
		if(query.exec(sql)) while(query.next()) result << query.value(0).toString();
		result.sort();
		return result;
	};
	TypeSelection photos, films;
	photos.add(FileType::GT_IMAGE);
	films.add(FileType::GT_VIDEO);
	QVERIFY(TestFiles::selectTypes(*mDB, photos));
	QVERIFY(scanSource() != 0);
	QCOMPARE(names("SELECT filename FROM Entry"), QStringList({"a.jpg", "b.png"}));
	QCOMPARE(names("SELECT name FROM Folder WHERE parent IS NOT NULL"), QStringList({"both", "deep", "photos"}));

	mDB->close();
	mFile = mDir->filePath("films.thumbarium");
	mDB->setFile(mFile);
	QVERIFY(mDB->create());
	QVERIFY(TestFiles::selectTypes(*mDB, films));
	const DataBase::Id medium = scanSource();
	QVERIFY(medium != 0);
	QCOMPARE(names("SELECT filename FROM Entry"), QStringList({"a.avi", "b.avi"}));
	QCOMPARE(names("SELECT name FROM Folder WHERE parent IS NOT NULL"), QStringList({"both", "deep", "films"}));

	// nothing new to find there
	ScanJob::Summary summary;
	QCOMPARE(refreshAll(medium, ScanJob::Cancel, &summary), Job::Cancelled);
	QCOMPARE(summary.added + summary.missing + summary.unwanted + summary.changed, 0);
	QVERIFY(!summary.doubtful);
}

void TestCatalog::typesOfMedium()
{
	addPhoto("a.jpg");
	QVERIFY(TestFiles::write(mSource.filePath("a.txt"), "x"));
	QVERIFY(TestFiles::write(mSource.filePath("a.xyz"), "x"));
	TypeSelection texts;
	texts.add(FileType::GT_TEXT);
	ScanJob job(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	job.setSelection(texts);
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(text("SELECT filename FROM Entry"), QString("a.txt"));
	QCOMPARE(refreshAll(job.medium(), ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 1);

	QVERIFY(CatalogSettings::setOwnSelection(mDB, job.medium(), std::nullopt));
	QVERIFY(CatalogSettings::selectionChanged(mDB));
	QCOMPARE(count("SELECT scanned FROM Medium"), 0);
	ScanJob::Summary summary;
	QCOMPARE(refreshAll(job.medium(), ScanJob::KeepMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.added, 2);
	QVERIFY(!summary.doubtful);		// the new ones are no surprise
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 3);
}

void TestCatalog::comicsWereArchives()
{
	QVERIFY(TestFiles::write(mSource.filePath("a.cbz"), TestFiles::zip({{"1.jpg", TestFiles::encoded(TestFiles::picture(300, 450), "JPG")}})));
	QVERIFY(TestFiles::write(mSource.filePath("b.zip"), TestFiles::zip({{"1.txt", "x"}})));
	const DataBase::Id medium = scanSource();
	QCOMPARE(count("SELECT generictype FROM Entry WHERE filename = 'a.cbz'"), 10);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 2);

	// as version 0.4 has left it
	QSqlQuery query = mDB->newQuery();
	QVERIFY(query.exec("UPDATE Entry SET generictype = 8"));
	QVERIFY(query.exec("DELETE FROM Preview"));
	query.finish();
	ScanJob::Summary summary;
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.unfinished, 1);
	QCOMPARE(count("SELECT generictype FROM Entry WHERE filename = 'a.cbz'"), 10);
	QCOMPARE(count("SELECT generictype FROM Entry WHERE filename = 'b.zip'"), 8);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 2);
	QCOMPARE(count("SELECT pages FROM Detail d JOIN Entry e ON e.id = d.entry WHERE filename = 'a.cbz'"), 1);
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.unfinished, 0);

	// could not be read as an archive, or the program had not come to it
	for(const char *status : {"3, fingerprint = x'01'", "1, fingerprint = NULL"}) {
		QVERIFY(query.exec(QString("UPDATE Entry SET generictype = 8, status = %1 WHERE filename = 'a.cbz'").arg(status)));
		QVERIFY(query.exec("DELETE FROM Preview"));
		query.finish();
		QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
		QCOMPARE(count("SELECT count(*) FROM Entry WHERE filename = 'a.cbz' AND generictype = 10 AND status = 0"), 1);
		QCOMPARE(count("SELECT count(*) FROM Preview"), 2);
	}
}

void TestCatalog::unwantedFiles()
{
	addPhoto("a.jpg");
	addPhoto("b/c/gone.jpg");
	QVERIFY(mSource.mkpath("texts/deep"));
	QVERIFY(TestFiles::write(mSource.filePath("texts/deep/a.txt"), "x"));
	const DataBase::Id medium = scanSource();
	QVERIFY(QFile::remove(mSource.filePath("b/c/gone.jpg")));
	QCOMPARE(count("SELECT count(*) FROM Folder"), 5);

	TypeSelection photos;
	photos.add(FileType::GT_IMAGE);
	QVERIFY(TestFiles::selectTypes(*mDB, photos));
	ScanJob::Summary summary;
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.unwanted, 1);
	QCOMPARE(summary.missing, 1);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 3);
	QCOMPARE(refreshAll(medium, ScanJob::RemoveUnwanted), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 2);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 3);		// no empty ones are left
	QCOMPARE(refreshAll(medium, ScanJob::RemoveBoth), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 1);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 1);
	QVERIFY(QFile::exists(mSource.filePath("texts/deep/a.txt")));
}

void TestCatalog::keptAndChosenAgain()
{
	addPhoto("a.jpg");
	addPhoto("b.jpg", 1);
	QVERIFY(TestFiles::write(mSource.filePath("a.txt"), "x"));
	const DataBase::Id medium = scanSource();
	count("UPDATE Entry SET status = 5 WHERE filename = 'a.jpg'");
	count("DELETE FROM Preview WHERE entry = (SELECT id FROM Entry WHERE filename = 'b.jpg')");
	count("DELETE FROM Detail WHERE entry = (SELECT id FROM Entry WHERE filename = 'b.jpg')");
	count("UPDATE Entry SET status = 1, fingerprint = NULL WHERE filename = 'b.jpg'");

	TypeSelection texts;
	texts.add(FileType::GT_TEXT);
	QVERIFY(TestFiles::selectTypes(*mDB, texts));
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 3);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status <> 0"), 0);		// nothing is left to read
	QCOMPARE(count("SELECT count(*) FROM Preview"), 2);

	QVERIFY(TestFiles::selectTypes(*mDB));
	ScanJob::Summary summary;
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.unfinished, 2);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 4);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE length(fingerprint) > 0"), 3);
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.unfinished, 0);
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
	// large enough that a fast computer is not done before the first progress report
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(4000, 3000), "JPG");
	for(int i = 0; i < 300; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("%1.jpg").arg(i)), jpeg));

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
	count("UPDATE Entry SET status = 4, fingerprint = x'' WHERE filename = 'culprit.jpg'");

	ScanJob job(mFile, mSource.path(), medium, nullptr);
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(job.failedFiles(), 1);
	QCOMPARE(count("SELECT status FROM Entry WHERE filename = 'harmless.jpg'"), 0);
	QCOMPARE(count("SELECT status FROM Entry WHERE filename = 'culprit.jpg'"), 3);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 4);		// what is known stays

	// the first time it may have been a power cut
	count("UPDATE Entry SET status = 4, fingerprint = NULL");
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0 AND length(fingerprint) > 0"), 2);
}

// The drive does not deliver the end of a film: there are pictures, but the user has to know
void TestCatalog::partlyRead()
{
#ifdef Q_OS_WIN
	const QString path = mSource.filePath("half.avi");
	QVERIFY(TestFiles::write(path, TestFiles::avi(640, 360, 400, 5)));
	const qint64 size = QFileInfo(path).size();
	const HANDLE file = CreateFileW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(path).utf16()), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
	QVERIFY(file != INVALID_HANDLE_VALUE);
	const auto closed = qScopeGuard([file] { CloseHandle(file); });
	QVERIFY(LockFile(file, static_cast<DWORD>(size / 2), 0, static_cast<DWORD>(size / 4), 0));

	ScanJob job(mFile, mSource.path(), "Halb", FolderRecord::FR_HDD);
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 3 AND error IS NOT NULL"), 1);
	QVERIFY(count("SELECT count(*) FROM Preview") > 0);
	QCOMPARE(job.failedFiles(), 1);		// it was in the catalog, but nobody was told
#else
	QSKIP("Only Windows can lock a part of a file");
#endif
}

// Another program, or another computer, holds the catalog for a while
void TestCatalog::catalogInUse()
{
	addPhoto("a.jpg");
	DataBase other;
	other.setFile(mFile);
	QVERIFY(other.init() && other.open());
	QSqlQuery lock = other.newQuery();
	QVERIFY(lock.exec("BEGIN EXCLUSIVE"));
	mDB->close();

	// cancelled soon
	ScanJob first(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	first.setPatient(true);
	first.start();
	QTest::qWait(300);
	QElapsedTimer timer;
	timer.start();
	first.cancel();
	QVERIFY(first.wait(10000));
	QCOMPARE(first.result(), Job::Cancelled);
	QVERIFY(timer.elapsed() < 5000);

	// or goes on by itself
	ScanJob second(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	second.setPatient(true);
	second.start();
	QTest::qWait(3000);
	QVERIFY(lock.exec("COMMIT"));
	QVERIFY(second.wait(20000));
	QCOMPARE(second.result(), Job::Succeeded);
	QVERIFY(mDB->open());
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 1);
}

// From the queue: by then another disk may be in the same place, or the number in the
// catalog may belong to another medium
void TestCatalog::expectedMedium()
{
	addPhoto("a.jpg");
	const QString name = ".ident";
	QVERIFY(MediumRecord::writeMark(mSource.path(), name, MediumRecord::newMark()));
	const MediumRecord volume = MediumRecord::fromPath(mSource.path(), name);
	QVERIFY(!volume.mark.isEmpty());

	MediumRecord other = volume;
	other.mark = MediumRecord::newMark();
	ScanJob wrong(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	wrong.setExpected(other);
	wrong.start();
	QVERIFY(wrong.wait(20000));
	QCOMPARE(wrong.result(), Job::Failed);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 0);

	ScanJob right(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	right.setExpected(volume);
	right.start();
	QVERIFY(right.wait(20000));
	QCOMPARE(right.result(), Job::Succeeded);
	QVERIFY(right.isListed() && !right.token().isEmpty());

	ScanJob reused(mFile, mSource.path(), right.medium(), [](const ScanJob::Summary &) { return ScanJob::KeepMissing; });
	reused.setToken("another", "Entferntes");
	reused.start();
	QVERIFY(reused.wait(20000));
	QCOMPARE(reused.result(), Job::Failed);
	QVERIFY(reused.errorText().contains("Entferntes"));
}

// Several connections in one program: everybody gets through, and nobody waits for ever
void TestCatalog::writersTakeTurns()
{
	QVERIFY(mDB->newQuery().exec("CREATE TABLE Turn (writer INTEGER)"));
	QList<QThread *>  threads;
	std::atomic<int>  failed{0};
	for(int t = 0; t < 4; t++) {
		threads << QThread::create([this, t, &failed] {
			DataBase db;
			db.setFile(mFile);
			if(!db.init() || !db.open()) { failed++; return; }
			for(int i = 0; i < 25; i++) {
				if(!db.beginTransaction() || !db.newQuery().exec(QString("INSERT INTO Turn VALUES (%1)").arg(t))) failed++;
				QThread::msleep(2);
				if((i % 5) == 4) db.rollback();
				else if(!db.commit()) failed++;
			}
		});
		threads.last()->start();
	}
	for(QThread *thread : threads) QVERIFY(thread->wait(60000));
	qDeleteAll(threads);
	QCOMPARE(failed.load(), 0);
	QCOMPARE(count("SELECT count(*) FROM Turn"), 80);

	// it gives up after its patience, and does not keep its place then
	QVERIFY(mDB->beginTransaction());
	DataBase other;
	other.setFile(mFile);
	other.setPatience(200);
	QVERIFY(other.init() && other.open());
	QVERIFY(!other.beginTransaction() && other.isBusy());
	QVERIFY(mDB->commit());
	QVERIFY(other.beginTransaction() && other.commit());
	QVERIFY(mDB->beginTransaction() && mDB->commit());
}

// Two media at the same time, into the same catalog
void TestCatalog::twoJobs()
{
	const QString second = mDir->filePath("second");
	QVERIFY(QDir().mkpath(second));
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(1200, 900), "JPG");
	for(int i = 0; i < 100; i++) {
		QVERIFY(TestFiles::write(mSource.filePath(QString("%1.jpg").arg(i)), jpeg));
		QVERIFY(TestFiles::write(QDir(second).filePath(QString("%1.jpg").arg(i)), jpeg));
	}
	ScanJob one(mFile, mSource.path(), "A", FolderRecord::FR_FOLDER), two(mFile, second, "B", FolderRecord::FR_FOLDER);
	for(ScanJob *job : {&one, &two}) {
		job->setShare(2);
		job->start();
	}
	QVERIFY(one.wait(60000) && two.wait(60000));
	QCOMPARE(one.result(), Job::Succeeded);
	QCOMPARE(two.result(), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 200);
	QCOMPARE(count("SELECT count(DISTINCT entry) FROM Preview"), 200);
}

// Another program has removed the medium, and the next one got its number
void TestCatalog::removeOther()
{
	addPhoto("a.jpg");
	const DataBase::Id medium = scanSource();
	const QString	   before = token(medium);
	RemoveJob first(mFile, medium, before, "CD");
	QCOMPARE(run(first), Job::Succeeded);
	QCOMPARE(scanSource(), medium);

	RemoveJob second(mFile, medium, before, "CD");
	QCOMPARE(run(second), Job::Failed);
	QVERIFY(second.errorText().contains("CD"));
	QCOMPARE(count("SELECT count(*) FROM Entry"), 1);
	RemoveJob third(mFile, medium, token(medium), "CD");
	QCOMPARE(run(third), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 0);
}

// Where the drive was there is an empty folder for a moment
void TestCatalog::newMediumDropsOut()
{
	for(int i = 0; i < 5; i++) addPhoto(QString("%1.jpg").arg(i), i);
	const QString path = mSource.path(), away = path + "-away", id = ".thumbarium-id";
	QVERIFY(MediumRecord::writeMark(path, id, MediumRecord::newMark()));
	ScanJob		  job(mFile, path, "CD", FolderRecord::FR_HDD);
	int			  dropped = 0;
	job.setPatient(true);
	connect(&job, &Job::progress, &job, [&](const JobProgress &state) {
		if((dropped > 0) || (state.step != ScanJob::tr("Looking for files"))) return;
		dropped += QDir().rename(path, away) && QDir().mkpath(path) && MediumRecord::writeMark(path, id, MediumRecord::newMark());		// clearly not the medium
	}, Qt::DirectConnection);
	connect(&job, &ScanJob::mediumAway, &job, [&](bool gone) {
		if(gone) dropped += QDir(path).removeRecursively() && QDir().rename(away, path);
	}, Qt::DirectConnection);
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(dropped, 2);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 5);
	QCOMPARE(job.summary().added, 5);
}

void TestCatalog::ignoredNames()
{
	for(const char *name : {"._a.jpg", ".Trash-1", "Desktop.ini", ".thumbarium-x"}) QVERIFY2(!OriginalFile::originalProblem(name).isEmpty(), name);
	for(const char *name : {"a.jpg", "_a.jpg", ".hidden.jpg"}) QVERIFY2(OriginalFile::originalProblem(name).isEmpty(), name);
}

// A Mac stores a slash in a name like this
void TestCatalog::nameWithColon()
{
#ifdef Q_OS_WIN
	QSKIP("not possible on Windows");
#endif
	QVERIFY(QDir().mkpath(mSource.path() + "/:Fotos"));
	for(const char *name : {"/:a.jpg", "/:Fotos/b.jpg"}) QVERIFY(TestFiles::write(mSource.path() + name, TestFiles::encoded(TestFiles::picture(400, 300), "JPG")));
	QVERIFY(scanSource() != 0);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 2);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 2);
}

void TestCatalog::busyIsNotDamaged()
{
	std::atomic<bool> done{false};
	std::unique_ptr<QThread> writer(QThread::create([this, &done] {
		DataBase db;
		db.setFile(mFile);
		if(!db.init() || !db.open()) return;
		QSqlQuery query = db.newQuery();
		while(!done) {
			query.exec("BEGIN EXCLUSIVE");
			query.exec("COMMIT");
		}
	}));
	writer->start();
	QStringList wrong;
	int			opened = 0;
	for(int i = 0; i < 1500; i++) {
		DataBase db;
		db.setFile(mFile);
		db.setPatience(1);
		if(!db.init()) continue;
		if(db.open())		  opened++;
		else if(!db.isBusy()) wrong << db.errorText();
	}
	done = true;
	writer->wait();
	QCOMPARE(wrong, QStringList());
	QVERIFY(opened > 0);
}

// What cannot be decrypted is not lost by changing something else
void TestCatalog::damagedDetailsStay()
{
	DataBase db;
	QVERIFY(db.init());
	db.setFile(mDir->filePath("details.thumbarium"));
	QVERIFY(db.create("Geheim 123") && db.beginTransaction());
	const DataBase::Id folder = db.resolveFolderPath("CD", QString(), FolderRecord::FR_CD, true);
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec(QString("INSERT INTO Entry (filename, folder) VALUES ('a.jpg', %1)").arg(folder)));
	const EntryRef file{query.lastInsertId().toLongLong(), folder, "a.jpg"};
	QVERIFY(EntryMeta::save(&db, file.id, {{"Ort", "Berlin"}, {"Wer", "Anna"}}));
	QVERIFY(query.exec("UPDATE Meta SET sealed = randomblob(60) WHERE position = 0") && db.commit());

	bool			  broken = false;
	EntryMeta::Values values;
	QVERIFY(EntryMeta::load(&db, file.id, values, &broken));
	QVERIFY(broken);
	QCOMPARE(values, EntryMeta::Values({{"Wer", "Anna"}}));
	int skipped = 0, damaged = 0;
	QVERIFY(EntryMeta::write(&db, {file}, {{"Jahr", {"1984"}, false}}, skipped, &damaged));
	QCOMPARE(damaged, 1);
	QVERIFY(query.exec("SELECT count(*) FROM Meta") && query.next());
	QCOMPARE(query.value(0).toInt(), 2);
}

void TestCatalog::sharedDrives()
{
	const QStringList here = Drive::disks(mSource.path());
	QVERIFY(!here.isEmpty());
	QVERIFY(Drive::isShared(here, Drive::disks(mDir->path())));
#ifdef Q_OS_WIN
	const bool local = !Drive::isNetwork(mSource.path());
#else
	const bool local = QStorageInfo(mSource.path()).device().startsWith("/dev/");
#endif
	if(local) QVERIFY2(!here.contains("?"), "the drive of the temporary folder is not recognized");
	QVERIFY(!Drive::isShared({"1"}, {"2", "3"}));
	QVERIFY(Drive::isShared({"1", "2"}, {"2", "3"}));
	QVERIFY(Drive::isShared({"?"}, {"2"}));		// nobody knows
#ifndef Q_OS_WIN
	// as Linux shows them: a partition on a RAID of two partitions, and a LUKS on it
	const QString sys = mDir->filePath("sys"), block = sys + "/block";
	QVERIFY(QDir().mkpath(block));
	for(const char *device : {"sda", "sda/sda1", "sdb", "sdb/sdb1", "md0", "md0/md0p1", "dm-0"}) {
		const QString path = sys + "/devices/" + device;
		QVERIFY(QDir().mkpath(path));
		QVERIFY(QFile::link(path, block + '/' + QFileInfo(path).fileName()));
		if(QString(device).contains('/')) QVERIFY(TestFiles::write(path + "/partition", "1"));
	}
	QVERIFY(QDir().mkpath(sys + "/devices/md0/slaves") && QDir().mkpath(sys + "/devices/dm-0/slaves"));
	for(const char *part : {"sda/sda1", "sdb/sdb1"}) QVERIFY(QFile::link(sys + "/devices/" + part, sys + "/devices/md0/slaves/" + QFileInfo(part).fileName()));
	QVERIFY(QFile::link(sys + "/devices/md0/md0p1", sys + "/devices/dm-0/slaves/md0p1"));
	const auto disks = [&block](const char *name) {
		QStringList result;
		Drive::addLinuxDisks(block, name, result);
		result.sort();
		return result;
	};
	QCOMPARE(disks("sda1"), QStringList("sda"));
	for(const char *name : {"md0", "md0p1", "dm-0"}) QCOMPARE(disks(name), (QStringList{"sda", "sdb"}));
#endif
#ifdef Q_OS_MACOS
	QVERIFY(!here.contains("?"));
	QCOMPARE(here, Drive::disks("/"));
#endif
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
	QVERIFY(TestFiles::removeFolder(mSource.filePath("gone folder")));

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

// A thumbnail chosen by the user stays, also when the film has changed
void TestCatalog::chosenThumbSurvives()
{
	const QString film = mSource.filePath("film.avi");
	QVERIFY(TestFiles::write(film, TestFiles::avi(320, 240, 200, 5)));
	const DataBase::Id medium = scanSource();
	QVERIFY(medium > 0);
	const int entry = count("SELECT id FROM Entry");
	const int time	= count("SELECT timems FROM Preview WHERE kind = 2 ORDER BY position LIMIT 1 OFFSET 9");
	QCOMPARE(count("SELECT count(*) FROM Preview WHERE kind = 0 AND timems > 0"), 0);
	QVERIFY(!ThumbnailRecord::chooseFrame(mDB, entry, time + 1));
	QVERIFY(ThumbnailRecord::chooseFrame(mDB, entry, time));
	QCOMPARE(count("SELECT timems FROM Preview WHERE kind = 0"), time);

	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT timems FROM Preview WHERE kind = 0"), time);

	// longer now: made again from the picture closest to the chosen time
	QVERIFY(TestFiles::write(film, TestFiles::avi(320, 240, 250, 5)));
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Preview WHERE kind = 0"), 1);
	QCOMPARE(count("SELECT timems FROM Preview WHERE kind = 0"), time);
	QSqlQuery query = mDB->newQuery();
	query.prepare("SELECT (SELECT image FROM Preview WHERE kind = 0), image FROM Preview WHERE kind = 2 ORDER BY abs(timems - ?) LIMIT 1");
	query.addBindValue(time);
	QVERIFY(query.exec() && query.next());
	const QImage thumb = QImage::fromData(query.value(0).toByteArray()), frame = QImage::fromData(query.value(1).toByteArray());
	const QColor a = thumb.pixelColor(2, 2), b = frame.pixelColor(2, 2);
	QVERIFY(qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue()) < 20);
	query.finish();

	// unreadable for a while: the choice is not forgotten
	QVERIFY(TestFiles::write(film, "x"));
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QVERIFY(TestFiles::write(film, TestFiles::avi(320, 240, 200, 5)));
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT timems FROM Preview WHERE kind = 0"), time);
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
	QVERIFY(TestFiles::removeFolder(mSource.path()));

	ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::RemoveMissing; });
	QCOMPARE(run(job), Job::Failed);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 2);

	MediumRecord record;
	QVERIFY(record.load(mDB, medium));
	QVERIFY(record.locate().isEmpty());
}

void TestCatalog::refreshWrongMedium()
{
	addPhoto("a.jpg");
	const DataBase::Id medium = scanSource();

	MediumRecord record;
	QVERIFY(record.load(mDB, medium));
	QCOMPARE(record.locate().size(), 1);
	QCOMPARE(record.locate().constFirst().match, knownVolume() ? MediumRecord::Same : MediumRecord::Unsure);
	QCOMPARE(record.locate().constFirst().path, QDir(mSource.canonicalPath()).path());

	// the same path, but another disc in the drive
	count("UPDATE Medium SET serialwindows = 'X', serialmacos = 'X', seriallinux = 'X', label = 'other', size = 1");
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

// Same name and size, but no serial number to compare: the content decides
void TestCatalog::doubtfulMedium()
{
	for(int i = 0; i < 10; i++) addPhoto(QString("IMG_%1.jpg").arg(i), i);
	const DataBase::Id medium = scanSource();
	const auto		   forget = [&] { count("UPDATE Medium SET serialwindows = '', serialmacos = '', seriallinux = ''"); };
	const auto		   names  = [&] { return count("SELECT count(*) FROM Entry"); };
	ScanJob::Summary   summary;

	// the right one: nothing to ask, and the number is known from now on
	forget();
	MediumRecord record;
	QVERIFY(record.load(mDB, medium));
	QCOMPARE(record.match(MediumRecord::fromPath(mSource.path())), MediumRecord::Unsure);
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing, &summary), Job::Succeeded);
	QVERIFY(!summary.doubtful);
	QCOMPARE(summary.recognized, 10);
	QVERIFY(record.load(mDB, medium));
	QCOMPARE(record.match(MediumRecord::fromPath(mSource.path())), knownVolume() ? MediumRecord::Same : MediumRecord::Unsure);

	// another stick from the same camera: same names, other pictures
	for(int i = 0; i < 10; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("IMG_%1.jpg").arg(i)), TestFiles::encoded(TestFiles::picture(700 + i, 500, i), "JPG")));
	addPhoto("more.jpg");
	forget();
	QCOMPARE(refreshAll(medium, ScanJob::Cancel, &summary), Job::Cancelled);
	QVERIFY(summary.doubtful);
	QCOMPARE(summary.known, 10);
	QCOMPARE(summary.recognized, 0);
	QCOMPARE(names(), 10);
	// nobody there to ask
	ScanJob silent(mFile, mSource.path(), medium, nullptr);
	QCOMPARE(run(silent), Job::Failed);
	QCOMPARE(names(), 10);

	// chosen by hand: compared as well, even on the right volume
	QVERIFY(QDir(mDir->path()).mkpath("wrong"));
	ScanJob wrong(mFile, mDir->filePath("wrong"), medium, [](const ScanJob::Summary &found) { return found.doubtful ? ScanJob::Cancel : ScanJob::RemoveMissing; });
	wrong.setAnyVolume(true);
	QCOMPARE(run(wrong), Job::Cancelled);
	QCOMPARE(names(), 10);
}

// Same number, e.g. sticks written from one image, but another content
void TestCatalog::copiedVolume()
{
	for(int i = 0; i < 4; i++) addPhoto(QString("IMG_%1.jpg").arg(i), i);
	const DataBase::Id medium = scanSource();
	ScanJob::Summary   summary;
	for(int i = 0; i < 4; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("IMG_%1.jpg").arg(i)), TestFiles::encoded(TestFiles::picture(700 + i, 500, i), "JPG")));
	QCOMPARE(refreshAll(medium, ScanJob::Cancel, &summary), Job::Cancelled);
	QVERIFY(summary.doubtful);
	QCOMPARE(summary.recognized, 0);
	QCOMPARE(summary.changed, 4);
}

// Number unknown: some files of the same size, but another time, are enough to ask
void TestCatalog::halfChanged()
{
	for(int i = 0; i < 10; i++) addPhoto(QString("IMG_%1.jpg").arg(i), i);
	const DataBase::Id medium = scanSource();
	ScanJob::Summary   summary;
	for(int i = 0; i < 5; i++) {
		QFile file(mSource.filePath(QString("IMG_%1.jpg").arg(i)));
		QVERIFY(file.open(QIODevice::ReadWrite));
		QVERIFY(file.setFileTime(QDateTime::currentDateTime().addDays(-100), QFileDevice::FileModificationTime));
	}

	// right number: that happens
	QCOMPARE(refreshAll(medium, ScanJob::Cancel, &summary), Job::Cancelled);
	QCOMPARE(summary.doubtful, !knownVolume());

	count("UPDATE Medium SET serialwindows = '', serialmacos = '', seriallinux = ''");
	QCOMPARE(refreshAll(medium, ScanJob::Cancel, &summary), Job::Cancelled);
	QVERIFY(summary.doubtful);
	QCOMPARE(summary.recognized, 5);
}

// Nothing to compare, as the only folder with known files cannot be read
void TestCatalog::hiddenDoubt()
{
#ifdef Q_OS_WIN
	QSKIP("needs Unix permissions");
#else
	addPhoto("DCIM/a.jpg");
	const DataBase::Id medium = scanSource();
	addPhoto("foreign.jpg");
	const QString folder = mSource.filePath("DCIM");
	QVERIFY(QFile::setPermissions(folder, QFileDevice::Permissions()));
	const bool		 listable = !QDir(folder).entryList(QDir::Files).isEmpty();
	ScanJob::Summary summary;
	const Job::Result result = listable ? Job::Cancelled : refreshAll(medium, ScanJob::Cancel, &summary);
	QVERIFY(QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
	if(listable) QSKIP("running as root");
	QCOMPARE(result, Job::Cancelled);
	QVERIFY(summary.doubtful);
#endif
}

// Another system tells another name and no number to compare: chosen by hand,
// the content fits, and what that system knows is kept
void TestCatalog::unnamedElsewhere()
{
	addPhoto("a.jpg");
	const DataBase::Id medium = scanSource();
	const int		   other  = (MediumRecord::thisSystem() == MediumRecord::Windows) ? MediumRecord::MacOS : MediumRecord::Windows;
	MediumRecord	   record;
	QVERIFY(record.load(mDB, medium));
	record.serials[MediumRecord::thisSystem()].clear();
	record.serials[other] = "FROM-THERE";
	record.label		  = "a name from there";
	record.size			  = 1;
	QVERIFY(record.save(mDB));
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Failed);

	ScanJob chosen(mFile, mSource.path(), medium, nullptr);
	chosen.setAnyVolume(true);
	QCOMPARE(run(chosen), Job::Succeeded);
	QVERIFY(record.load(mDB, medium));
	QCOMPARE(record.serials[other], QString("FROM-THERE"));
}

// The old catalog survives if the new one cannot be made
// A crash leaves a journal, which must not get into the new catalog
void TestCatalog::replaceAfterCrash()
{
	const QString folder = mDir->filePath("crash"), file = folder + "/a.thumbarium", kept = mDir->filePath("kept");
	QVERIFY(QDir().mkpath(folder));
	{
		DataBase db;
		QVERIFY(db.init());
		db.setFile(file);
		QVERIFY(db.create());
		QSqlQuery query = db.newQuery();
		QVERIFY(query.exec("CREATE TABLE Filler (data BLOB)"));
		QVERIFY(query.exec("WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 300) INSERT INTO Filler SELECT randomblob(3000) FROM n"));
		// written to the file, but not finished
		QVERIFY(query.exec("PRAGMA cache_spill = ON") && query.exec("PRAGMA cache_size = 5"));
		QVERIFY(db.beginTransaction());
		QVERIFY(query.exec("CREATE TABLE More (data BLOB)"));		// changes the first page, too
		QVERIFY(query.exec("UPDATE Filler SET data = randomblob(3000)"));
		QVERIFY(QFile::copy(file, kept));
		QVERIFY(QFile::copy(file + "-journal", kept + "-journal"));
		query.finish();
	}
	QVERIFY(QFile::remove(file));
	QVERIFY(QFile::copy(kept, file) && QFile::copy(kept + "-journal", file + "-journal"));

	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY2(db.create("password"), qPrintable(db.errorText()));
	QVERIFY(TestFiles::selectTypes(db));
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("PRAGMA integrity_check") && query.next());
	QCOMPARE(query.value(0).toString(), QString("ok"));
	QCOMPARE(QDir(folder).entryList(QDir::Files), QStringList("a.thumbarium"));
}

void TestCatalog::replaceInUse()
{
	const QString folder = mDir->filePath("use"), file = folder + "/a.thumbarium";
	QVERIFY(QDir().mkpath(folder));
	DataBase first, second;
	QVERIFY(first.init() && second.init());
	first.setFile(file);
	second.setFile(file);
	QVERIFY(first.create());
#ifdef Q_OS_WIN
	QVERIFY(!second.create());
	QVERIFY(!second.errorText().isEmpty());
	QVERIFY(first.newQuery().exec("SELECT * FROM Settings"));
	QCOMPARE(QDir(folder).entryList(QDir::Files), QStringList("a.thumbarium"));
#endif
	first.close();

	// protected against writing: stays
	QVERIFY(QFile::setPermissions(file, QFileDevice::ReadOwner));
	const bool created = second.create();
	QFile::setPermissions(file, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
	if(created) QSKIP("running as root");
	QCOMPARE(QDir(folder).entryList(QDir::Files), QStringList("a.thumbarium"));
	QVERIFY(second.create());

	// a path nearly as long as SQLite can open
	QString name = mDir->filePath("x");
	name += QString(235 - name.size() - 11, 'x') + ".thumbarium";
	second.close();
	second.setFile(name);
	QVERIFY2(second.create(), qPrintable(second.errorText()));
}

void TestCatalog::failedCreate()
{
#ifdef Q_OS_WIN
	QSKIP("needs Unix permissions");
#else
	const QString folder = mDir->filePath("locked"), file = folder + "/a.thumbarium";
	QVERIFY(QDir().mkpath(folder));
	QVERIFY(TestFiles::write(file, "precious"));
	QVERIFY(QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	const bool created = db.create();
	QVERIFY(QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
	if(created) QSKIP("running as root");
	QVERIFY(!db.errorText().isEmpty());
	QFile old(file);
	QVERIFY(old.open(QIODevice::ReadOnly));
	QCOMPARE(old.readAll(), QByteArray("precious"));
	old.close();

	// replaced when it works, and nothing else is left behind
	QVERIFY2(db.create("password"), qPrintable(db.errorText()));
	QVERIFY(TestFiles::selectTypes(db));
	QCOMPARE(db.file(), file);
	QCOMPARE(QDir(folder).entryList(QDir::Files), QStringList("a.thumbarium"));

	// encryption does not vanish with its row
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("DELETE FROM Protection"));
	const QByteArray catalog = db.cipher().catalog();
	db.close();
	QVERIFY(!db.open());
	QVERIFY(!db.needsPassword());
	Cipher::forget(catalog);
#endif
}

// The catalog travels between computers and learns the number each one tells
void TestCatalog::otherSystem()
{
	addPhoto("a.jpg");
	const DataBase::Id medium = scanSource();
	const int		   other  = (MediumRecord::thisSystem() == MediumRecord::Windows) ? MediumRecord::MacOS : MediumRecord::Windows;

	MediumRecord record;
	QVERIFY(record.load(mDB, medium));
	const QString own = record.serials[MediumRecord::thisSystem()];
	if(own.isEmpty()) QSKIP("this volume has no serial number");
	record.serials[MediumRecord::thisSystem()].clear();
	record.serials[other] = "FROM-THERE";
	QVERIFY(record.save(mDB));

	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QVERIFY(record.load(mDB, medium));
	QCOMPARE(record.serials[MediumRecord::thisSystem()], own);
	QCOMPARE(record.serials[other], QString("FROM-THERE"));

	// moved to a new disk: the old numbers are worth nothing
	record.serials[MediumRecord::thisSystem()] = "OLD";
	QVERIFY(record.save(mDB));
	ScanJob moved(mFile, mSource.path(), medium, nullptr);
	moved.setAnyVolume(true);
	QCOMPARE(run(moved), Job::Succeeded);
	QVERIFY(record.load(mDB, medium));
	QCOMPARE(record.serials[MediumRecord::thisSystem()], own);
	QVERIFY(record.serials[other].isEmpty());
}

void TestCatalog::encrypted()
{
	const QString	 file	  = mDir->filePath("secret.thumbarium");
	const QString	 password = QString::fromUtf8("Gr\xc3\xbc\xc3\x9f" "e 123");
	const QByteArray photo	  = TestFiles::jpegWithExif(TestFiles::picture(1200, 800));
	QVERIFY(TestFiles::write(mSource.filePath("a.jpg"), photo));
	QVERIFY(TestFiles::write(mSource.filePath("b.pdf"), TestFiles::pdf(1, 595, 842)));
	QVERIFY(TestFiles::write(mSource.filePath("c.jpg"), TestFiles::jpegWithMore(TestFiles::picture(1200, 800))));

	QByteArray catalog;
	{
		DataBase db;
		QVERIFY(db.init());
		db.setFile(file);
		QVERIFY2(db.create(password), qPrintable(db.errorText()));
		QVERIFY(TestFiles::selectTypes(db));
		QVERIFY(db.cipher().isActive());
		catalog = db.cipher().catalog();

		// the job opens the catalog by itself
		ScanJob job(file, mSource.path(), "CD", FolderRecord::FR_CD);
		QCOMPARE(run(job), Job::Succeeded);
		QCOMPARE(job.failedFiles(), 0);

		QSqlQuery query = db.newQuery();
		QVERIFY(query.exec("SELECT id FROM Entry ORDER BY filename") && query.next());
		const DataBase::Id first = query.value(0).toLongLong();
		QVERIFY(query.next());
		const DataBase::Id second = query.value(0).toLongLong();
		QVERIFY(query.next());
		const DataBase::Id third = query.value(0).toLongLong();		// not every file system lists by name
		query.finish();
		ThumbnailRecord thumb(&db);
		QVERIFY(thumb.loadByEntry(first));
		QVERIFY(!QImage::fromData(thumb.getImageData()).isNull());
		EntryDetail detail;
		QVERIFY(detail.load(&db, first));
		QVERIFY(!detail.camera.isEmpty());
		QVERIFY(detail.latitude.has_value());
		QVERIFY(detail.load(&db, second));
		QCOMPARE(detail.title, QString("Ein Titel"));
		QVERIFY(detail.load(&db, third));
		QCOMPARE(detail.extra.value("description"), QString("Sonnenaufgang"));
		QVERIFY(db.beginTransaction());
		QVERIFY(EntryMeta::save(&db, first, {{"Geheimfeld", "Geheimwert"}}));
		QVERIFY(db.commit());
		EntryMeta::Values own;
		QVERIFY(EntryMeta::load(&db, first, own));
		QCOMPARE(own, EntryMeta::Values({{"Geheimfeld", "Geheimwert"}}));

		// pictures in exchanged places do not open
		QVERIFY(query.exec(QString("UPDATE Preview SET image = (SELECT image FROM Preview WHERE entry = %1 AND kind = 0) WHERE entry = %2 AND kind = 0").arg(second).arg(first)));
		QVERIFY(thumb.loadByEntry(first));
		QVERIFY(thumb.getImageData().isEmpty());
	}

	// nothing of it can be found in the file
	QFile raw(file);
	QVERIFY(raw.open(QIODevice::ReadOnly));
	const QByteArray content = raw.readAll();
	raw.close();
	QVERIFY(content.contains("a.jpg"));		// names stay readable
	QVERIFY(!content.contains(QByteArray::fromHex("ffd8ff")));
	QVERIFY(!content.contains("JFIF"));
	QVERIFY(!content.contains("Ein Titel"));
	QVERIFY(!content.contains("Geheim"));
	QVERIFY(!content.contains("Sonnenaufgang"));
	QVERIFY(!content.contains("Nikkor"));
	QVERIFY(!content.contains(QByteArray::fromHex("00470065006800650069006d")));
	QVERIFY(!content.contains(QByteArray::fromHex("00450069006e00200054")));		// the same in UTF-16
	QVERIFY(!content.contains(password.toUtf8()));

	Cipher::forget(catalog);
	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(!db.open());
	QVERIFY(db.needsPassword());
	QVERIFY(!db.open("wrong password"));
	QVERIFY(db.needsPassword());
	QVERIFY(!db.isOpen());
	QVERIFY(!db.cipher().isActive());
	QVERIFY(db.open(password.normalized(QString::NormalizationForm_D)));		// typed on another system
	Cipher::forget(catalog);
}

void TestCatalog::encryptedFilm()
{
	const QString file = mDir->filePath("film.thumbarium");
	DataBase	  db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.create("password"));
	QVERIFY(TestFiles::selectTypes(db));
	QVERIFY(TestFiles::write(mSource.filePath("a.avi"), TestFiles::avi(320, 240, 100, 5)));
	ScanJob job(file, mSource.path(), "CD", FolderRecord::FR_CD);
	QCOMPARE(run(job), Job::Succeeded);

	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("SELECT entry, timems FROM Preview WHERE kind = 2 AND position > 3 LIMIT 1") && query.next());
	const DataBase::Id entry = query.value(0).toLongLong();
	const qint64	   time	 = query.value(1).toLongLong();
	query.finish();
	ThumbnailRecord thumb(&db);
	QVERIFY(thumb.loadByEntry(entry));
	const QByteArray before = thumb.getImageData();
	QVERIFY(ThumbnailRecord::chooseFrame(&db, entry, time));
	QVERIFY(thumb.loadByEntry(entry));
	QVERIFY(!QImage::fromData(thumb.getImageData()).isNull());
	QVERIFY(thumb.getImageData() != before);
	Cipher::forget(db.cipher().catalog());
}

void TestCatalog::changedPassword()
{
	DataBase db;
	QVERIFY(db.init());
	db.setFile(mDir->filePath("change.thumbarium"));
	QVERIFY(db.create("first password"));
	QVERIFY(TestFiles::selectTypes(db));
	const QByteArray catalog = db.cipher().catalog(), sealed = db.cipher().seal("text", "place");

	QCOMPARE(db.changePassword("wrong", "second password"), Cipher::PasswordWrong);
	QCOMPARE(db.changePassword("", "second password"), Cipher::PasswordWrong);
	QCOMPARE(db.changePassword("first password", "second password"), Cipher::Ready);
	db.close();
	Cipher::forget(catalog);
	QVERIFY(!db.open("first password"));
	QVERIFY(db.open("second password"));
	QCOMPARE(db.cipher().open(sealed, "place").value_or(QByteArray()), QByteArray("text"));
	QVERIFY(!db.cipher().open(sealed, "other").has_value());

	// a damaged entry must not cost all memory
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("UPDATE Protection SET memory = 2000000000"));
	db.close();
	QVERIFY(!db.open("second password"));
	QVERIFY(!db.needsPassword());
	Cipher::forget(catalog);

	// without a password nothing changes
	QVERIFY(!mDB->cipher().isActive());
	QCOMPARE(mDB->cipher().seal("text", "place"), QByteArray("text"));
}

void TestCatalog::mediumLost()
{
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(2000, 1500), "JPG");
	for(int i = 0; i < 400; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("%1.jpg").arg(i)), jpeg));

	ScanJob job(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	std::atomic<bool> reading{false};
	connect(&job, &Job::progress, &job, [&reading](const JobProgress &state) { if(state.count > 0 && state.fraction > 0.0) reading = true; }, Qt::DirectConnection);
	job.start();
	QTRY_VERIFY(reading);

	// Windows refuses while a file is open, so try until it fits in between
	const QString away = mDir->filePath("away");
	bool		  gone = false;
	while(!gone && job.isRunning()) gone = QDir().rename(mSource.path(), away);
	QVERIFY(gone);
	QVERIFY(job.wait(30000));
	QCOMPARE(job.result(), Job::Failed);
	QVERIFY(!job.errorText().isEmpty());
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 3"), 0);
	QVERIFY(count("SELECT count(*) FROM Entry WHERE status = 1") > 0);

	QVERIFY(QDir().rename(away, mSource.path()));
	QCOMPARE(refreshAll(job.medium(), ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 400);
}

// A patient job waits for the medium instead of giving up
void TestCatalog::mediumComesBack()
{
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(2000, 1500), "JPG");
	for(int i = 0; i < 400; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("%1.jpg").arg(i)), jpeg));

	ScanJob job(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	job.setPatient(true);
	std::atomic<bool> reading{false}, waiting{false};
	connect(&job, &Job::progress, &job, [&](const JobProgress &state) {
		if((state.count > 0) && (state.fraction > 0.0)) reading = true;
		if(state.step.contains("connect")) waiting = true;
	}, Qt::DirectConnection);
	job.start();
	QTRY_VERIFY(reading);
	const QString away = mDir->filePath("away");
	bool		  gone = false;
	while(!gone && job.isRunning()) gone = QDir().rename(mSource.path(), away);
	QVERIFY(gone);
	QTRY_VERIFY_WITH_TIMEOUT(waiting, 20000);
	QTest::qWait(500);
	QVERIFY(job.isRunning());
	QVERIFY(QDir().rename(away, mSource.path()));
	QVERIFY(job.wait(60000));
	QCOMPARE(job.result(), Job::Succeeded);
	QCOMPARE(job.failedFiles(), 0);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 400);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 800);
}

// Writing fails for a moment, as it does when a network drive has hiccups
void TestCatalog::catalogBusyForAWhile()
{
	for(int i = 0; i < 20; i++) addPhoto(QString("%1/a.jpg").arg(i), i);
	count("CREATE TRIGGER Hiccup BEFORE INSERT ON Preview BEGIN SELECT RAISE(ABORT, 'test'); END");
	QCOMPARE(count("SELECT count(*) FROM sqlite_master WHERE type = 'trigger' AND name = 'Hiccup'"), 1);

	ScanJob job(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	job.setPatient(true);
	std::atomic<bool> trouble{false};
	connect(&job, &Job::progress, &job, [&](const JobProgress &state) { if(state.step.contains("trying again")) trouble = true; }, Qt::DirectConnection);
	job.start();
	QTRY_VERIFY(trouble);
	count("DROP TRIGGER Hiccup");
	QVERIFY(job.wait(30000));
	QCOMPARE(job.result(), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 20);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 40);
}

// It stays impossible: nothing is lost, and the next run goes on
void TestCatalog::catalogBroken()
{
	for(int i = 0; i < 5; i++) addPhoto(QString("%1.jpg").arg(i), i);
	count("CREATE TRIGGER Hiccup BEFORE INSERT ON Preview BEGIN SELECT RAISE(ABORT, 'test'); END");
	ScanJob job(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	QCOMPARE(run(job), Job::Failed);
	QVERIFY(!job.errorText().isEmpty());
	QVERIFY(job.medium() != 0);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 5);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status IN (0, 3)"), 0);

	count("DROP TRIGGER Hiccup");
	QCOMPARE(refreshAll(job.medium(), ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 5);
}

// Not all names are known yet: the next run finds the others, without doubts
void TestCatalog::cancelledListing()
{
	for(int folder = 0; folder < 60; folder++) {
		QVERIFY(mSource.mkpath(QString::number(folder)));
		for(int i = 0; i < 200; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("%1/%2.txt").arg(folder).arg(i)), "x"));
	}
	ScanJob job(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	connect(&job, &ScanJob::entered, &job, [&job] { job.cancel(); }, Qt::DirectConnection);
	QCOMPARE(run(job), Job::Cancelled);
	QVERIFY(job.medium() != 0);
	const int known = count("SELECT count(*) FROM Entry");
	QVERIFY(known > 0);
	QVERIFY(known < 12000);
	QCOMPARE(count("SELECT count(*) FROM Medium WHERE scanned > 0"), 0);

	// "content only" would miss the rest
	ScanJob second(mFile, mSource.path(), job.medium(), [](const ScanJob::Summary &summary) { return summary.doubtful ? ScanJob::Cancel : ScanJob::KeepMissing; });
	second.setContentOnly(true);
	QCOMPARE(run(second), Job::Succeeded);
	QCOMPARE(second.summary().missing, 0);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 12000);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 61);
	QCOMPARE(count("SELECT count(*) FROM Medium WHERE scanned > 0"), 1);
}

void TestCatalog::contentOnly()
{
	addPhoto("a.jpg");
	const DataBase::Id medium = scanSource();
	count("UPDATE Entry SET status = 1");
	addPhoto("b.jpg");
	ScanJob job(mFile, mSource.path(), medium, nullptr);
	job.setContentOnly(true);
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), knownVolume() ? 1 : 2);
}

// Files never read before come first; the others keep their old pictures so long
void TestCatalog::newBeforeOutdated()
{
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(2000, 1500), "JPG");
	for(int i = 0; i < 100; i++) addPhoto(QString("old%1.jpg").arg(i), i);
	const DataBase::Id medium = scanSource();
	for(int i = 0; i < 45; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("old%1.jpg").arg(i)), jpeg));
	for(int i = 0; i < 100; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("new%1.jpg").arg(i)), jpeg));

	ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::KeepMissing; });
	connect(&job, &ScanJob::stored, &job, [&job] { job.cancel(); }, Qt::DirectConnection);
	QCOMPARE(run(job), Job::Cancelled);
	QVERIFY(count("SELECT count(*) FROM Entry WHERE status = 0 AND filename LIKE 'new%'") > 0);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 5"), 45);
	QCOMPARE(count("SELECT count(*) FROM Preview p JOIN Entry e ON e.id = p.entry WHERE e.filename LIKE 'old%'"), 200);

	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 200);
	QCOMPARE(count("SELECT count(*) FROM Detail WHERE width = 2000"), 145);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 400);
}

// What is done can be seen before the whole portion is, and counts only once
void TestCatalog::storedInBetween()
{
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(6000, 4000), "JPG");
	for(int i = 0; i < 12; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("%1.jpg").arg(i)), jpeg));
	QVERIFY(TestFiles::write(mSource.filePath("bad.jpg"), "nothing"));
	ScanJob job(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	job.setThreads(1);
	job.setStoreInterval(0);
	int	 times = 0;
	bool between = false;
	JobProgress last;
	connect(&job, &ScanJob::stored, &job, [&] {
		times++;
		DataBase other;			// this is the thread of the job
		other.setFile(mFile);
		if(!other.init() || !other.open()) return;
		QSqlQuery query = other.newQuery();
		if(query.exec("SELECT sum(status = 0), sum(status = 2) FROM Entry") && query.next()) between = between || ((query.value(0).toInt() > 0) && (query.value(1).toInt() > 0));
	}, Qt::DirectConnection);
	connect(&job, &Job::progress, &job, [&last](const JobProgress &state) { last = state; }, Qt::DirectConnection);
	QCOMPARE(run(job), Job::Succeeded);
	QVERIFY(between);
	QVERIFY(times > 2);
	QCOMPARE(job.failedFiles(), 1);
	QVERIFY(last.count <= 13);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 12);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 3"), 1);
	QCOMPARE(count("SELECT count(DISTINCT entry) FROM Preview"), 12);
}

void TestCatalog::preferredFolder()
{
	for(int i = 0; i < 150; i++) addPhoto(QString("a/%1.jpg").arg(i), i);
	for(int i = 0; i < 3; i++) addPhoto(QString("z/%1.jpg").arg(i), i);
	const DataBase::Id medium = scanSource();
	count("UPDATE Entry SET status = 1");
	ScanJob job(mFile, mSource.path(), medium, nullptr);
	job.prefer(count("SELECT id FROM Folder WHERE name = 'z'"));
	connect(&job, &ScanJob::stored, &job, [&job] { job.cancel(); }, Qt::DirectConnection);
	QCOMPARE(run(job), Job::Cancelled);
	QCOMPARE(count("SELECT count(*) FROM Entry e JOIN Folder f ON f.id = e.folder WHERE f.name = 'z' AND e.status = 0"), 3);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 1"), 150);
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 153);
}

// More folders than fit into one portion, also when most of them vanish
void TestCatalog::manyFolders()
{
	for(int i = 0; i < 6000; i++) {
		QVERIFY(mSource.mkpath(QString("%1/%2").arg(i / 100).arg(i)));
		QVERIFY(TestFiles::write(mSource.filePath(QString("%1/%2/a.txt").arg(i / 100).arg(i)), "x"));
	}
	for(int i = 0; i < 1200; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("7/%1.txt").arg(i)), "x"));
	const DataBase::Id medium = scanSource();
	QCOMPARE(count("SELECT count(*) FROM Folder"), 1 + 60 + 6000);
	QCOMPARE(count("SELECT count(*) FROM Folder f JOIN Folder p ON p.id = f.parent WHERE p.name = '7' AND CAST(f.name AS INTEGER) / 100 = 7"), 100);
	for(int i = 5; i < 60; i++) QVERIFY(TestFiles::removeFolder(mSource.filePath(QString::number(i))));
	ScanJob::Summary summary;
	QVERIFY(TestFiles::write(mSource.filePath("one.txt"), "x"));
	QCOMPARE(refreshAll(medium, ScanJob::RemoveMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.missing, 1200 + 5500);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 1 + 5 + 500);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 1 + 500);
}

void TestCatalog::lockedFileIsReadLater()
{
	addPhoto("a.jpg");
	QVERIFY(TestFiles::write(mSource.filePath("broken.jpg"), "x"));
	const DataBase::Id medium = scanSource();
	// as if a.jpg could not be opened
	count("UPDATE Entry SET status = 3, fingerprint = NULL WHERE filename = 'a.jpg'");
	count("UPDATE Entry SET error = 'old' WHERE filename = 'broken.jpg'");

	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT status FROM Entry WHERE filename = 'a.jpg'"), 0);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE error = 'old'"), 1);

	// one that made the program crash twice is left alone when the medium is refreshed
	QVERIFY(TestFiles::write(mSource.filePath("crash.jpg"), "x"));
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	count("UPDATE Entry SET fingerprint = x'', error = 'crash' WHERE filename = 'crash.jpg'");
	ScanJob damaged(mFile, mSource.path(), medium, nullptr);
	damaged.setRetryDamaged(true);
	QCOMPARE(run(damaged), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE error = 'old'"), 0);
	QCOMPARE(count("SELECT status FROM Entry WHERE filename = 'broken.jpg'"), 3);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE error = 'crash'"), 1);

	ScanJob again(mFile, mSource.path(), medium, nullptr);
	again.setRetryFailed(true);
	QCOMPARE(run(again), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE error = 'crash'"), 0);
	QCOMPARE(count("SELECT status FROM Entry WHERE filename = 'broken.jpg'"), 3);
}

void TestCatalog::cancelledFilm()
{
	// 4K and many pictures, or a fast computer is done before anybody can cancel
	CatalogSettings::Values values;
	values.framesPerVideo = 30;
	mDB->getSettings()->setValues(CatalogSettings::key(FileType::GT_VIDEO), values);
	QVERIFY(mDB->getSettings()->save(mDB));
	const QByteArray film = TestFiles::avi(3840, 2160, 32, 1);
	for(int i = 0; i < 12; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("%1.avi").arg(i)), film));

	ScanJob job(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	job.start();
	QTRY_VERIFY(count("SELECT count(*) FROM Entry WHERE status = 2") > 0);
	QTest::qWait(60);
	job.cancel();
	QVERIFY(job.wait(10000));
	QCOMPARE(job.result(), Job::Cancelled);
	// finished films have all 31 pictures
	QCOMPARE(count("SELECT count(*) FROM Entry e WHERE status = 0 AND (SELECT count(*) FROM Preview p WHERE p.entry = e.id) <> 31"), 0);
	QCOMPARE(refreshAll(job.medium(), ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 12 * 31);
}

static const QString Composed	= QString::fromUtf8("M\xc3\xbcnchen");
static const QString Decomposed = QString::fromUtf8("Mu\xcc\x88nchen");

void TestCatalog::otherSpelling_data()
{
	QTest::addColumn<QString>("before");
	QTest::addColumn<QString>("after");
	QTest::newRow("umlaut") << Composed << Decomposed;
	QTest::newRow("umlaut back") << Decomposed << Composed;
	QTest::newRow("capitals") << "URLAUB" << "Urlaub";
}

void TestCatalog::otherSpelling()
{
	QFETCH(QString, before);
	QFETCH(QString, after);

	addPhoto(before + "/" + before + ".jpg");
	addPhoto(before + "/changed.jpg", 1);
	const DataBase::Id medium = scanSource();
	const int		   id	  = count("SELECT id FROM Entry WHERE filename <> 'changed.jpg'");

	QVERIFY(QDir().rename(mSource.filePath(before), mSource.filePath("x")));
	QVERIFY(QDir().rename(mSource.filePath("x/" + before + ".jpg"), mSource.filePath("x/y")));
	QVERIFY(QDir().rename(mSource.filePath("x/y"), mSource.filePath("x/" + after + ".jpg")));
	QVERIFY(QDir().rename(mSource.filePath("x"), mSource.filePath(after)));
	QVERIFY(TestFiles::write(mSource.filePath(after + "/changed.jpg"), TestFiles::encoded(TestFiles::picture(900, 100, 2), "JPG")));
	addPhoto(after + "/new.jpg");

	ScanJob::Summary summary;
	QCOMPARE(refreshAll(medium, ScanJob::RemoveMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.missing, 0);
	QCOMPARE(summary.added, 1);
	QCOMPARE(summary.changed, 1);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 3);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 2);
#ifdef Q_OS_MACOS
	after = after.normalized(QString::NormalizationForm_C);		// Qt lists all names like this there
#endif
	QCOMPARE(count(QString("SELECT id FROM Entry WHERE filename = '%1.jpg'").arg(after)), id);
}

void TestCatalog::twins()
{
#ifdef Q_OS_MACOS
	QSKIP("the file system does not allow both");
#endif
	addPhoto(Composed + "/a.jpg", 1);
	addPhoto(Decomposed + "/a.jpg", 2);
	addPhoto(Composed + ".jpg", 3);
	addPhoto(Decomposed + ".jpg", 4);
	QVERIFY(TestFiles::write(mSource.filePath(Decomposed + ".jpg"), TestFiles::encoded(TestFiles::picture(900, 100, 2), "JPG")));
	const DataBase::Id medium = scanSource();
	QVERIFY(medium != 0);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 4);

	ScanJob::Summary summary;
	QCOMPARE(refreshAll(medium, ScanJob::RemoveMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.added + summary.changed + summary.missing, 0);
}

void TestCatalog::unreadableFolder()
{
	addPhoto(Composed + "/deep/a.jpg");
	addPhoto("gone.jpg");
	const DataBase::Id medium = scanSource();

	// spelled differently and locked
	const QString folder = mSource.filePath(Decomposed);
	QVERIFY(QDir().rename(mSource.filePath(Composed), mSource.filePath("x")));
	QVERIFY(QDir().rename(mSource.filePath("x"), folder));
	QVERIFY(QFile::remove(mSource.filePath("gone.jpg")));
#ifdef Q_OS_WIN
	const QString native = QDir::toNativeSeparators(folder);
	QCOMPARE(QProcess::execute("icacls", {native, "/deny", "*S-1-1-0:(RD)", "/q"}), 0);
#else
	QVERIFY(QFile::setPermissions(folder, QFileDevice::WriteOwner | QFileDevice::ExeOwner));
	if(!QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty()) QSKIP("running as root");
#endif
	ScanJob::Summary  summary;
	const Job::Result result = refreshAll(medium, ScanJob::RemoveMissing, &summary);
#ifdef Q_OS_WIN
	QCOMPARE(QProcess::execute("icacls", {native, "/remove:d", "*S-1-1-0", "/q"}), 0);
#else
	QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
#endif
	QCOMPARE(result, Job::Succeeded);
	QCOMPARE(summary.unreadable.size(), 1);
	QCOMPARE(summary.missing, 1);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE filename = 'a.jpg'"), 1);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE filename = 'gone.jpg'"), 0);
}

void TestCatalog::hiddenFiles()
{
	addPhoto(".hidden/a.jpg");
	addPhoto("b/c.jpg");
	const DataBase::Id medium = scanSource();
	QCOMPARE(count("SELECT count(*) FROM Entry"), 2);
#ifdef Q_OS_WIN
	QCOMPARE(QProcess::execute("attrib", {"+h", QDir::toNativeSeparators(mSource.filePath("b"))}), 0);
#endif
	QCOMPARE(refreshAll(medium, ScanJob::RemoveMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 2);
}

void TestCatalog::daylightSavingTime()
{
	addPhoto("a.jpg");
	addPhoto("b.jpg");
	const DataBase::Id medium = scanSource();
	count("UPDATE Entry SET mtime = mtime + 3600 WHERE filename = 'a.jpg'");
	count("UPDATE Entry SET mtime = mtime + 600 WHERE filename = 'b.jpg'");

	ScanJob::Summary summary;
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing, &summary), Job::Succeeded);
	QCOMPARE(summary.changed, 1);

	// The clock moved for all: without a fingerprint only the time tells that an original is
	// still the same. With one the content has to be compared, so there it stays.
	count("UPDATE Entry SET mtime = mtime + 3600 WHERE filename = 'b.jpg'");		// the other one still has it from above
	count("UPDATE Entry SET fingerprint = NULL WHERE filename = 'b.jpg'");
	const int a = count("SELECT mtime FROM Entry WHERE filename = 'a.jpg'"), b = count("SELECT mtime FROM Entry WHERE filename = 'b.jpg'");
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT mtime FROM Entry WHERE filename = 'a.jpg'"), a);
	QCOMPARE(count("SELECT mtime FROM Entry WHERE filename = 'b.jpg'"), b - 3600);

	// only one moved: that may be another file
	count("UPDATE Entry SET mtime = mtime - 7200, fingerprint = NULL WHERE filename = 'b.jpg'");
	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT mtime FROM Entry WHERE filename = 'b.jpg'"), b - 3600 - 7200);
}

void TestCatalog::changedToUnreadable()
{
	addPhoto("a.jpg");
	const DataBase::Id medium = scanSource();
	QCOMPARE(count("SELECT count(*) FROM Detail"), 1);
	QVERIFY(TestFiles::write(mSource.filePath("a.jpg"), "x"));

	QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Detail"), 0);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 0);
}

void TestCatalog::deleteRunningJob()
{
	for(int i = 0; i < 50; i++) addPhoto(QString("%1.jpg").arg(i), i);
	for(int i = 0; i < 20; i++) {
		ScanJob *job = new ScanJob(mFile, mSource.path(), QString::number(i), FolderRecord::FR_CD);
		job->start();
		if(i % 2) QTest::qWait(i);
		delete job;
	}
}

void TestCatalog::serials()
{
	typedef MediumRecord M;
	const auto match = [](M::System first, const char *a, M::System second, const char *b, const char *label = "a") {
		M one, two;
		one.serials[first]	= a;
		one.label			= "a";
		two.serials[second] = b;
		two.label			= label;
		return (one.match(two) == two.match(one)) ? one.match(two) : static_cast<M::Match>(-1);
	};
	QCOMPARE(match(M::Windows, "1234ABCD", M::Linux, "1234-ABCD", "x"), M::Same);
	QCOMPARE(match(M::Windows, "1234ABCD", M::Linux, "998877661234abcd", "x"), M::Same);
	QCOMPARE(match(M::MacOS, "0fc63daf-8483-4772-8e79-3d69d8477de4", M::MacOS, "0FC63DAF-8483-4772-8E79-3D69D8477DE4", "x"), M::Same);
	QCOMPARE(match(M::Windows, "1234ABCD", M::Linux, "1234-ABCE"), M::Different);
	QCOMPARE(match(M::Windows, "1234ABCD", M::Linux, "998877661234ABCE"), M::Different);
	QCOMPARE(match(M::Windows, "1234ABCD", M::Windows, "1234ABCE"), M::Different);
	// different systems, nothing to compare but name and size
	QCOMPARE(match(M::Windows, "1234ABCD", M::MacOS, "0fc63daf-8483-4772-8e79-3d69d8477de4"), M::Unsure);
	QCOMPARE(match(M::Windows, "1234ABCD", M::MacOS, "0fc63daf-8483-4772-8e79-3d69d8477de4", "x"), M::Different);
	QCOMPARE(match(M::Linux, "", M::Linux, ""), M::Unsure);
	// a volume without a name, and the date Linux takes from a CD
	QCOMPARE(match(M::Windows, "1234ABCD", M::MacOS, "0fc63daf-8483-4772-8e79-3d69d8477de4", ""), M::Unsure);
	QCOMPARE(match(M::Windows, "1234ABCD", M::MacOS, "0fc63daf-8483-4772-8e79-3d69d8477de4", "NO NAME"), M::Unsure);
	QCOMPARE(match(M::Windows, "1234ABCD", M::Linux, "2019-05-04-12-33-10-00"), M::Unsure);
}

// Such a drive shows the number of the disk behind it, and must not be taken for it
void TestCatalog::substDrive()
{
#ifdef Q_OS_WIN
	QString drive;
	for(char letter = 'Z'; (letter > 'M') && drive.isEmpty(); letter--) {
		if(!(GetLogicalDrives() & (1u << (letter - 'A')))) drive = QString(QChar(letter)) + ":";
	}
	if(drive.isEmpty()) QSKIP("no free drive letter");
	const std::wstring name = drive.toStdWString(), target = QDir::toNativeSeparators(mSource.path()).toStdWString();
	QVERIFY(DefineDosDeviceW(0, name.c_str(), target.c_str()));
	const MediumRecord record = MediumRecord::fromPath(drive + "/");
	const QList<MediumRecord::Place> places = record.locate();
	const bool removed = DefineDosDeviceW(DDD_REMOVE_DEFINITION | DDD_EXACT_MATCH_ON_REMOVE, name.c_str(), target.c_str());
	QVERIFY(removed);
	if(!knownVolume()) QSKIP("no serial number");
	QCOMPARE(places.size(), 1);
	QCOMPARE(places.constFirst().path, record.path);
#else
	QSKIP("only on Windows");
#endif
}

void TestCatalog::remove()
{
	for(int i = 0; i < 400; i++) addPhoto(QString("%1/a.jpg").arg(i), i);
	const DataBase::Id medium = scanSource();
	const qint64	   size	  = QFileInfo(mFile).size();
	const QStringList  before = state();

	RemoveJob job(mFile, medium, token(medium), "CD");
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(state(), before);
	for(const char *table : {"Folder", "Entry", "Preview", "Detail", "Medium"}) QCOMPARE(count(QString("SELECT count(*) FROM %1").arg(table)), 0);
	QVERIFY(QFileInfo(mFile).size() < size / 4);
}

// A drive that is back after a moment: its files are not damaged
void TestCatalog::shortDropout()
{
	addPhoto("a.jpg");
	const DataBase::Id medium = scanSource();
	count("UPDATE Entry SET status = 5");

	const QString file = mSource.filePath("a.jpg");
	QVERIFY(QFile::rename(file, file + ".away"));
	ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::KeepMissing; });
	job.setContentOnly(true);
	std::thread back([file] {
		QThread::msleep(250);
		QFile::rename(file + ".away", file);
	});
	const Job::Result result = run(job);
	back.join();
	QCOMPARE(result, Job::Succeeded);
	QCOMPARE(job.failedFiles(), 0);
	QCOMPARE(count("SELECT status FROM Entry"), 0);
	QCOMPARE(count("SELECT count(*) FROM Preview"), 2);
}

// The file is gone, but not its pictures
void TestCatalog::keepsWhatIsKnown()
{
	addPhoto("a.jpg");
	const DataBase::Id medium = scanSource();
	count("UPDATE Entry SET status = 5");
	QVERIFY(QFile::remove(mSource.filePath("a.jpg")));
	addPhoto("b.jpg");

	for(int i = 0; i < 2; i++) {
		QCOMPARE(refreshAll(medium, ScanJob::KeepMissing), Job::Succeeded);
		QCOMPARE(count("SELECT status FROM Entry WHERE filename = 'a.jpg'"), 3);
		QCOMPARE(count("SELECT count(*) FROM Preview JOIN Entry e ON e.id = entry WHERE filename = 'a.jpg'"), 2);
		QCOMPARE(count("SELECT count(*) FROM Detail JOIN Entry e ON e.id = entry WHERE filename = 'a.jpg'"), 1);
	}
}

// While a question is open, another program removes the medium and reads in another
// one: it gets the same numbers
void TestCatalog::numbersGivenAgain()
{
	addPhoto("sub/a.jpg");
	addPhoto("b.jpg");
	const DataBase::Id medium = scanSource();
	QVERIFY(TestFiles::removeFolder(mSource.filePath("sub")));

	ScanJob job(mFile, mSource.path(), medium, [&](const ScanJob::Summary &) {
		DataBase other;
		other.setFile(mFile);
		if(!other.init() || !other.open()) return ScanJob::Cancel;
		QSqlQuery query = other.newQuery();
		for(const char *sql : {"CREATE TEMP TABLE F AS SELECT * FROM Folder", "CREATE TEMP TABLE E AS SELECT * FROM Entry", "DELETE FROM Folder", "UPDATE F SET token = 'other'",
							   "INSERT INTO Folder SELECT * FROM F", "INSERT INTO Entry SELECT * FROM E"}) if(!query.exec(sql)) return ScanJob::Cancel;
		return ScanJob::RemoveMissing;
	});
	QCOMPARE(run(job), Job::Failed);
	QVERIFY2(job.errorText().contains("no longer in the catalog"), qPrintable(job.errorText()));
	QCOMPARE(count("SELECT count(*) FROM Entry"), 2);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 2);
	QCOMPARE(count("SELECT count(*) FROM Medium"), 0);
}

// One file is removed by another program just while it is read
void TestCatalog::removedMeanwhile()
{
	for(int i = 0; i < 100; i++) addPhoto(QString("%1.jpg").arg(i), i);
	ScanJob job(mFile, mSource.path(), "CD", FolderRecord::FR_CD);
	bool	removed = false;
	connect(&job, &ScanJob::stored, &job, [&] {
		if(removed) return;
		removed = true;
		DataBase other;
		other.setFile(mFile);
		if(!other.init() || !other.open()) return;
		other.newQuery().exec("DELETE FROM Entry WHERE status <> 0");
	}, Qt::DirectConnection);
	QCOMPARE(run(job), Job::Succeeded);
	QVERIFY(removed);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status <> 0"), 0);
}

// The file with the picture of the album is read last, after a crash
void TestCatalog::coverOfSuspect()
{
	const auto song = [this](int i, const QImage &cover) { return TestFiles::write(mSource.filePath(QString("%1.flac").arg(i)), TestFiles::flac({"TITLE=" + QByteArray::number(i)}, TestFiles::encoded(cover, "JPG"))); };
	const QImage first = TestFiles::picture(300, 300);
	for(int i = 0; i < 10; i++) QVERIFY(song(i, first));
	const DataBase::Id medium = scanSource();
	const int owner = count("SELECT entry FROM Detail WHERE cover = entry");
	QCOMPARE(count("SELECT count(*) FROM Detail WHERE cover = entry"), 1);

	QVERIFY(song(count(QString("SELECT CAST(filename AS INTEGER) FROM Entry WHERE id = %1").arg(owner)), TestFiles::picture(300, 300, 3)));
	count(QString("UPDATE Entry SET status = 2 WHERE id = %1").arg(owner));
	ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::KeepMissing; });
	job.setContentOnly(true);
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 10);
	QCOMPARE(count("SELECT count(*) FROM Detail WHERE cover = entry"), 2);
}

void TestCatalog::removeInPortions()
{
	for(int i = 0; i < 30; i++) addPhoto(QString("a/%1/x/a.jpg").arg(i), i);
	const DataBase::Id medium = scanSource();

	RemoveJob job(mFile, medium, token(medium), "CD");
	job.setPortion(4);
	QCOMPARE(run(job), Job::Succeeded);
	for(const char *table : {"Folder", "Entry", "Preview", "Detail", "Medium"}) QCOMPARE(count(QString("SELECT count(*) FROM %1").arg(table)), 0);

	// cancelled in between: what is left is still in order
	QVERIFY(mSource.mkpath("b"));
	for(int i = 0; i < 1000; i++) {
		QVERIFY(mSource.mkpath(QString("b/%1").arg(i)));
		QVERIFY(TestFiles::write(mSource.filePath(QString("b/%1/a.txt").arg(i)), "x"));
	}
	const DataBase::Id again = scanSource();
	const int files = 1030;
	RemoveJob second(mFile, again, token(again), "CD");
	second.setPortion(1);
	connect(&second, &Job::progress, &second, [&second](const JobProgress &state) { if(state.count > 0) second.cancel(); }, Qt::DirectConnection);
	QCOMPARE(run(second), Job::Cancelled);
	QVERIFY(count("SELECT count(*) FROM Entry") > 0);
	QVERIFY(count("SELECT count(*) FROM Entry") < files);
	QCOMPARE(count("SELECT scanned FROM Medium"), 0);
	QCOMPARE(refreshAll(again, ScanJob::KeepMissing), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), files);
	QVERIFY(count("SELECT scanned FROM Medium") > 0);
}

// The drive of the catalog goes away and comes back
void TestCatalog::readerSurvives()
{
	addPhoto("a.jpg");
	QVERIFY(scanSource() != 0);
	mDB->close();
	const QString away = mFile + ".away";
	CatalogReader reader(mFile);
	int			  files = -1, failures = 0;
	const auto	  ask = [&] {
		reader.add([&files](const CatalogReader::Reading &reading) {
			QSqlQuery query = reading.db.newQuery();
			if(!query.exec("SELECT count(*) FROM Entry") || !query.next()) return false;
			const int result = query.value(0).toInt();
			reading.deliver([&files, result] { files = result; });
			return true;
		}, [&failures] { failures++; });
	};

	QVERIFY(QFile::rename(mFile, away));
	ask();
	QTRY_COMPARE_WITH_TIMEOUT(failures, 1, 10000);
	QVERIFY(QFile::rename(away, mFile));
	ask();
	QTRY_COMPARE(files, 1);
	QCOMPARE(failures, 1);
	QVERIFY(mDB->open());
}

// Nothing of a question that is no longer interesting arrives
void TestCatalog::readerIsReplaced()
{
	QStringList		  arrived;
	std::atomic<bool> running{false};
	{
		CatalogReader reader(mFile);
		reader.add([&](const CatalogReader::Reading &reading) {
			reading.deliver([&] { arrived << "old"; });
			running = true;
			while(!reading.isStopped()) QThread::msleep(1);
			reading.deliver([&] { arrived << "old"; });
			return true;
		}, [&] { arrived << "failed"; });
		while(!running) QThread::msleep(1);
		reader.replace([&](const CatalogReader::Reading &reading) { reading.deliver([&] { arrived << "new"; }); return true; });
		QTRY_VERIFY(!arrived.isEmpty());
		QTest::qWait(50);
		QCOMPARE(arrived, QStringList{"new"});

		running = false;
		reader.add([&](const CatalogReader::Reading &reading) { reading.deliver([&] { arrived << "late"; }); running = true; return true; });
		while(!running) QThread::msleep(1);
	}
	QTest::qWait(50);
	QCOMPARE(arrived, QStringList{"new"});
}

void TestCatalog::removeCancelled()
{
	for(int i = 0; i < 5; i++) addPhoto(QString("%1/a.jpg").arg(i), i);
	const DataBase::Id medium = scanSource();

	RemoveJob job(mFile, medium, token(medium), "CD");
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

void TestCatalog::cdCatTypes()
{
	const QString file = mDir->filePath("cdcat.xml");
	QVERIFY(TestFiles::write(file, "<catalog><media name=\"M\" type=\"CD\"><directory name=\"d\"><file name=\"a.jpg\" size=\"1 b\"/><directory name=\"e\"><directory name=\"f\"><file name=\"a.txt\" size=\"1 b\"/></directory></directory></directory></media></catalog>"));
	TypeSelection photos;
	photos.add(FileType::GT_IMAGE);
	QVERIFY(TestFiles::selectTypes(*mDB, photos));
	CdCatImporter importer(mFile, file);
	QCOMPARE(run(importer), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 1);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 2);

	QVERIFY(TestFiles::selectTypes(*mDB, TypeSelection()));
	CdCatImporter nothing(mFile, file);
	QCOMPARE(run(nothing), Job::Failed);
}

void TestCatalog::cdCatOddities()
{
	const QString file = mDir->filePath("cdcat.xml");
	QVERIFY(TestFiles::write(file, "<catalog><media name=\"M\" type=\"CD\"><directory name=\"d\"><file name=\"a\" size=\"1 b\"/><file name=\"a\" size=\"1 b\"/><file size=\"1 b\"/></directory>"
							 "<directory name=\"d\"><file name=\"b\" size=\"1 b\"/></directory></media></catalog>"));
	CdCatImporter odd(mFile, file);
	QVERIFY2(run(odd) == Job::Succeeded, qPrintable(odd.errorText()));
	QCOMPARE(count("SELECT count(*) FROM Entry"), 2);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 2);

	QVERIFY(TestFiles::write(file, "<catalog><media name=\"deep\" type=\"CD\">" + QByteArray("<directory name=\"d\">").repeated(50000)));
	CdCatImporter deep(mFile, file);
	QCOMPARE(run(deep), Job::Failed);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 2);
}

// Only one folder: what has changed elsewhere is neither noticed nor touched
void TestCatalog::refreshFolder()
{
	addPhoto("A/a.jpg", 1);
	addPhoto("A/deep/b.jpg", 2);
	addPhoto("A/gone.jpg", 3);
	addPhoto("AB/c.jpg", 4);
	addPhoto("B/d.jpg", 5);
	addPhoto("top.jpg", 6);
	const DataBase::Id medium = scanSource();
	QVERIFY(medium != 0);
	const auto folder = [&](const QString &name) {
		QSqlQuery query = mDB->newQuery();
		query.exec("SELECT id, parent, name FROM Folder WHERE name = '" + name + "'");
		return query.next() ? EntryRef{query.value(0).toLongLong(), query.value(1).toLongLong(), query.value(2).toString()} : EntryRef();
	};
	QSqlQuery query = mDB->newQuery();
	QVERIFY(query.exec("UPDATE Medium SET scanned = 4711"));
	QVERIFY(query.exec("UPDATE Entry SET status = 1 WHERE filename = 'top.jpg'"));		// left over elsewhere

	QVERIFY(QFile::remove(mSource.filePath("A/gone.jpg")) && QFile::remove(mSource.filePath("AB/c.jpg")) && QFile::remove(mSource.filePath("B/d.jpg")));
	addPhoto("A/deep/new.jpg", 7);
	addPhoto("A/fresh/new.jpg", 8);
	addPhoto("B/other.jpg", 9);
	addPhoto("C/other.jpg", 10);
	QVERIFY(TestFiles::write(mSource.filePath("A/a.jpg"), TestFiles::encoded(TestFiles::picture(600, 500, 11), "JPG")));

	const auto refresh = [&](const ScanPart &part, ScanJob::Decision decision, ScanJob::Summary &summary) {
		ScanJob job(mFile, mSource.path(), medium, [decision](const ScanJob::Summary &) { return decision; });
		job.setPart(part);
		const Job::Result result = run(job);
		summary = job.summary();
		return result;
	};
	ScanJob::Summary summary;
	QCOMPARE(refresh({{folder("A"), folder("deep")}, {}}, ScanJob::RemoveMissing, summary), Job::Succeeded);
	QCOMPARE(summary.added, 2);
	QCOMPARE(summary.changed, 1);
	QCOMPARE(summary.missing, 1);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE filename IN ('gone.jpg', 'other.jpg')"), 0);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE filename IN ('c.jpg', 'd.jpg')"), 2);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE filename = 'new.jpg' AND status = 0"), 2);
	QCOMPARE(count("SELECT status FROM Entry WHERE filename = 'top.jpg'"), 1);
	QCOMPARE(count("SELECT width FROM Detail d JOIN Entry e ON d.entry = e.id WHERE filename = 'a.jpg'"), 600);
	QCOMPARE(count("SELECT scanned FROM Medium"), 4711);

	// the folder itself is gone
	QVERIFY(QDir(mSource.filePath("A")).removeRecursively());
	const int files = count("SELECT count(*) FROM Entry");
	QCOMPARE(refresh({{folder("A")}, {}}, ScanJob::KeepMissing, summary), Job::Succeeded);
	QCOMPARE(summary.missing, 4);
	QCOMPARE(count("SELECT count(*) FROM Entry"), files);
	QCOMPARE(refresh({{folder("deep")}, {}}, ScanJob::RemoveMissing, summary), Job::Succeeded);
	QCOMPARE(summary.missing, 2);		// the rest of A was not asked for
	QCOMPARE(count("SELECT count(*) FROM Entry"), files - 2);
	QVERIFY(folder("A").id != 0);

	// not in the catalog any more
	EntryRef other = folder("B");
	other.id	  += 1000;
	QCOMPARE(refresh({{other}, {}}, ScanJob::RemoveMissing, summary), Job::Failed);
	QCOMPARE(count("SELECT count(*) FROM Entry"), files - 2);
	QVERIFY(intact());
}

// They are read again though nothing has changed, and nothing else is
void TestCatalog::refreshFiles()
{
	addPhoto("A/a.jpg", 1);
	addPhoto("A/b.jpg", 2);
	addPhoto("A/gone.jpg", 3);
	addPhoto("A/goneToo.jpg", 4);
	QVERIFY(TestFiles::write(mSource.filePath("A/broken.jpg"), "not what the name says"));
	const DataBase::Id medium = scanSource();
	QVERIFY(medium != 0);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 3"), 1);
	const auto file = [&](const QString &name) {
		QSqlQuery query = mDB->newQuery();
		query.exec("SELECT id, folder, filename FROM Entry WHERE filename = '" + name + "'");
		return query.next() ? EntryRef{query.value(0).toLongLong(), query.value(1).toLongLong(), query.value(2).toString()} : EntryRef();
	};
	QSqlQuery query = mDB->newQuery();
	QVERIFY(query.exec("DELETE FROM Preview"));
	QVERIFY(QFile::remove(mSource.filePath("A/gone.jpg")) && QFile::remove(mSource.filePath("A/goneToo.jpg")));
	addPhoto("A/new.jpg", 5);

	ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::RemoveMissing; });
	job.setPart({{}, {file("a.jpg"), file("gone.jpg"), file("broken.jpg")}});
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(job.summary().missing, 1);
	QCOMPARE(job.summary().added, 0);
	QCOMPARE(job.failedFiles(), 1);
	QCOMPARE(count("SELECT count(*) FROM Entry"), 4);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE filename = 'goneToo.jpg'"), 1);
	QVERIFY(count("SELECT count(*) FROM Preview") > 0);
	QCOMPARE(count("SELECT count(DISTINCT entry) FROM Preview"), 1);
	QCOMPARE(count("SELECT count(*) FROM Preview p JOIN Entry e ON p.entry = e.id WHERE filename = 'a.jpg' AND kind = 0"), 1);
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status NOT IN (0, 3)"), 0);
	QVERIFY(intact());
}

// The chosen file has the picture of its album: the others must not lose it
void TestCatalog::refreshPartAlbum()
{
	const QByteArray cover = TestFiles::encoded(TestFiles::picture(400, 400, 1), "JPG");
	QVERIFY(mSource.mkpath("Platte"));
	for(int i = 0; i < 4; i++) QVERIFY(TestFiles::write(mSource.filePath(QString("Platte/%1.flac").arg(i)), TestFiles::flac({QString("TITLE=%1").arg(i).toUtf8()}, cover)));
	const DataBase::Id medium = scanSource();
	QVERIFY(medium != 0);
	const QString shared = "SELECT count(*) FROM Detail d JOIN Preview p ON p.entry = d.cover AND p.kind = 0";
	QCOMPARE(count(shared), 4);

	for(int round = 0; round < 2; round++) {
		QSqlQuery query = mDB->newQuery();
		QVERIFY(query.exec("SELECT e.id, e.folder, e.filename FROM Entry e JOIN Preview p ON p.entry = e.id LIMIT 1") && query.next());
		const EntryRef owner{query.value(0).toLongLong(), query.value(1).toLongLong(), query.value(2).toString()};
		query.finish();
		QVERIFY(query.exec("DELETE FROM Preview"));
		if(round == 1) QVERIFY(QFile::remove(mSource.filePath("Platte/" + owner.name)));
		ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::RemoveMissing; });
		job.setPart({{}, {owner}});
		QCOMPARE(run(job), Job::Succeeded);
		QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 4 - round);
		QCOMPARE(count(shared), 4 - round);
	}
}

// A part goes on after a pause, whatever names have become in between, and nothing is done twice
void TestCatalog::refreshPartPaused()
{
	addPhoto("Fotos/a.jpg", 1);
	addPhoto("Fotos/b.jpg", 2);
	addPhoto("More/c.jpg", 3);
	addPhoto("More/gone.jpg", 4);
	const DataBase::Id medium = scanSource();
	QVERIFY(medium != 0);
	QSqlQuery query = mDB->newQuery();
	// the disk has another spelling, or so it seems
	QVERIFY(query.exec("UPDATE Folder SET name = 'FOTOS' WHERE name = 'Fotos'") && query.exec("UPDATE Entry SET filename = 'C.jpg' WHERE filename = 'c.jpg'"));
	ScanPart part;
	QVERIFY(query.exec("SELECT id, parent, name FROM Folder WHERE name = 'FOTOS'") && query.next());
	part.folders << EntryRef{query.value(0).toLongLong(), query.value(1).toLongLong(), query.value(2).toString()};
	QVERIFY(query.exec("SELECT id, folder, filename FROM Entry WHERE filename IN ('C.jpg', 'gone.jpg')"));
	while(query.next()) part.files << EntryRef{query.value(0).toLongLong(), query.value(1).toLongLong(), query.value(2).toString()};
	QCOMPARE(part.files.size(), 2);
	query.finish();
	QVERIFY(QFile::remove(mSource.filePath("More/gone.jpg")));
	addPhoto("Fotos/new.jpg", 5);
	QVERIFY(query.exec("DELETE FROM Preview"));

	{
		ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::RemoveMissing; });
		job.setPart(part);
		connect(&job, &ScanJob::compared, &job, [&job] { job.cancel(); }, Qt::DirectConnection);
		QCOMPARE(run(job), Job::Cancelled);
		QVERIFY(job.isListed());
		QCOMPARE(job.summary().again, 1);
		QCOMPARE(count("SELECT count(*) FROM Entry WHERE status IN (1, 5)"), 2);
	}
	QCOMPARE(count("SELECT count(*) FROM Folder WHERE name = 'Fotos'"), 1);
	const auto resume = [&] {
		ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::RemoveMissing; });
		job.setPart(part);
		job.setContentOnly(true);
		return (run(job) == Job::Succeeded) && (job.summary().again == 0) && (job.summary().added == 0);
	};
	QVERIFY(resume());
	QCOMPARE(count("SELECT count(*) FROM Entry WHERE status = 0"), 4);
	QCOMPARE(count("SELECT count(DISTINCT entry) FROM Preview"), 2);		// the new one and the chosen one

	// nothing of it is left: that is no failure, and no reason to look at anything else
	addPhoto("other.jpg", 6);
	part.folders.clear();
	part.files.removeIf([](const EntryRef &file) { return file.name != "gone.jpg"; });
	QVERIFY(resume());
	QCOMPARE(count("SELECT count(*) FROM Entry"), 4);
	QVERIFY(intact());
}

// The whole medium and a selection in one job
void TestCatalog::refreshAllAgain()
{
	ScanPart files, folder;
	files.files << EntryRef{1, 2, "a"};
	folder.folders << EntryRef{3, 2, "b"};
	ScanPart both = files;
	both.add(folder);
	QVERIFY(!both.isEmpty() && (both.files.size() == 1) && (both.folders.size() == 1));
	both.add(files);
	QCOMPARE(both.files.size(), 1);
	both.add(ScanPart());
	QVERIFY(both.isEmpty() && both.folders.isEmpty() && (both.files.size() == 1));
	ScanPart whole;
	whole.add(files);
	QVERIFY(whole.isEmpty() && (whole.files.size() == 1));

	addPhoto("A/a.jpg", 1);
	addPhoto("A/b.jpg", 2);
	const DataBase::Id medium = scanSource();
	QVERIFY(medium != 0);
	addPhoto("B/new.jpg", 3);
	QSqlQuery query = mDB->newQuery();
	QVERIFY(query.exec("DELETE FROM Preview") && query.exec("SELECT id, folder, filename FROM Entry WHERE filename = 'a.jpg'") && query.next());
	ScanPart part;
	part.add({{}, {EntryRef{query.value(0).toLongLong(), query.value(1).toLongLong(), query.value(2).toString()}}});
	query.finish();
	ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::KeepMissing; });
	job.setPart(part);
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(job.summary().added, 1);
	QCOMPARE(job.summary().again, 1);
	QCOMPARE(count("SELECT count(DISTINCT entry) FROM Preview"), 2);
	QCOMPARE(count("SELECT count(*) FROM Preview p JOIN Entry e ON p.entry = e.id WHERE filename = 'b.jpg'"), 0);
}

// Read again although nothing has changed: what somebody picked stays at the same moments
void TestCatalog::refreshChosenFilm()
{
	QVERIFY(TestFiles::write(mSource.filePath("a.avi"), TestFiles::avi(320, 240, 100, 5)));
	const DataBase::Id medium = scanSource();
	QVERIFY(medium != 0);
	const DataBase::Id film	 = count("SELECT id FROM Entry");
	const int		   title = count("SELECT timems FROM Preview WHERE kind = 2 AND position = 3");
	QVERIFY((title > 0) && ThumbnailRecord::chooseFrame(mDB, film, title));
	QSqlQuery query = mDB->newQuery();
	QVERIFY(query.exec("DELETE FROM Preview WHERE kind = 2 AND position NOT IN (1, 3, 6)") && query.exec("UPDATE Entry SET curated = 1") && query.exec("UPDATE Preview SET width = 1"));
	const QString moments = "SELECT sum(timems * timems) FROM Preview WHERE kind = 2";
	const int	  same	  = count(moments);
	QVERIFY(query.exec("SELECT id, folder, filename FROM Entry") && query.next());
	ScanJob job(mFile, mSource.path(), medium, [](const ScanJob::Summary &) { return ScanJob::KeepMissing; });
	job.setPart({{}, {EntryRef{query.value(0).toLongLong(), query.value(1).toLongLong(), query.value(2).toString()}}});
	query.finish();
	QCOMPARE(run(job), Job::Succeeded);
	QCOMPARE(count("SELECT count(*) FROM Preview WHERE width = 1"), 0);		// they are all new
	QCOMPARE(count("SELECT count(*) FROM Preview WHERE kind = 2"), 3);
	QCOMPARE(count(moments), same);
	QCOMPARE(count("SELECT timems FROM Preview WHERE kind = 0"), title);
	QCOMPARE(count("SELECT curated FROM Entry"), 1);
}

THUMBARIUM_TEST_MAIN(TestCatalog)
#include "tst_catalog.moc"
