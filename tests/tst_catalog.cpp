// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "cdcatimporter.h"
#include "contentviewitem.h"
#include "database.h"
#include "scanmedia.h"
#include "settingsrecord.h"
#include "thumbnailrecord.h"

#include <QBuffer>
#include <QTemporaryDir>
#include <QAbstractButton>
#include <QtTest>

// receives the signal every ContentViewItem connects to its parent view
class DummyView : public QObject
{
	Q_OBJECT

	public slots:
		void selectEntry(DataBase::Id) {}
};

class TestCatalog : public QObject
{
	Q_OBJECT

	private slots:
		void init();
		void cleanup();

		void createAndReopen();
		void settingsOfSecondCatalog();
		void similarFolderNames_data();
		void similarFolderNames();
		void thumbnailIcon_data();
		void thumbnailIcon();
		void drivePaths();
		void scanSkipsBrokenFiles();
		void cdCatSizes();

	private:
		QTemporaryDir *mDir = nullptr;
		DataBase	  *mDB  = nullptr;

		int count(const QString &sql)
		{
			QSqlQuery query = mDB->newQuery();
			return (query.exec(sql) && query.next()) ? query.value(0).toInt() : -1;
		}
};

void TestCatalog::init()
{
	mDir = new QTemporaryDir;
	mDB  = new DataBase;
	QVERIFY(mDB->init());
	mDB->setFile(mDir->filePath("a.thumbarium"));
	QVERIFY(mDB->create());
}

void TestCatalog::cleanup()
{
	mDB->close();
	delete mDB;
	delete mDir;
}

void TestCatalog::createAndReopen()
{
	mDB->close();
	QVERIFY(mDB->open());
	QCOMPARE(mDB->getSettings()->getThumbnailsPerVideo(), 15);
}

void TestCatalog::settingsOfSecondCatalog()
{
	mDB->close();
	QVERIFY(mDB->open());
	mDB->close();
	mDB->setFile(mDir->filePath("b.thumbarium"));
	QVERIFY(mDB->create());
	QCOMPARE(count("SELECT count(*) FROM Settings"), 1);
}

void TestCatalog::similarFolderNames_data()
{
	QTest::addColumn<QString>("first");
	QTest::addColumn<QString>("second");
	QTest::newRow("underscore") << "Urlaub 2019" << "Urlaub_2019";
	QTest::newRow("percent") << "100 Fotos" << "100%";
	QTest::newRow("case") << "Fotos" << "fotos";
	QTest::newRow("umlaut") << QString::fromUtf8("M\xc3\xbcnchen") << "M_nchen";
}

void TestCatalog::similarFolderNames()
{
	QFETCH(QString, first);
	QFETCH(QString, second);

	const DataBase::Id a = mDB->resolveFolderPath("CD", first, 1, true);
	const DataBase::Id b = mDB->resolveFolderPath("CD", second, 1, true);

	QVERIFY(a != b);
	QCOMPARE(mDB->resolveFolderPath("CD", first, 1, true), a);
}

void TestCatalog::thumbnailIcon_data()
{
	QTest::addColumn<QSize>("size");
	QTest::newRow("same size") << QSize(64, 64);
	QTest::newRow("same width") << QSize(64, 48);
	QTest::newRow("larger") << QSize(256, 192);
}

void TestCatalog::thumbnailIcon()
{
	QFETCH(QSize, size);

	EntryRecord entry(mDB);
	entry.setFileName("a.jpg");
	entry.setFolder(mDB->resolveFolderPath("CD", "", 1, true));
	entry.setGenericType(FileType::GT_IMAGE);
	entry.setSpecificType(FileType::ST_JPEG);
	entry.setFileSize(1);
	QVERIFY(entry.save());

	QImage image(size, QImage::Format_RGB32);
	image.fill(Qt::red);
	QByteArray data;
	QBuffer buffer(&data);
	QVERIFY(image.save(&buffer, "JPG"));

	ThumbnailRecord thumb(mDB);
	thumb.setEntry(entry.getId());
	thumb.setImageData(data);
	QVERIFY(thumb.save());

	DummyView view;
	ContentViewItem item(nullptr, &entry, 64, 64, 0, mDB, &view);
	QVERIFY(!item.findChild<QAbstractButton *>()->icon().isNull());
}

// a medium may be a whole drive, where the base path already ends with "/"
void TestCatalog::drivePaths()
{
	QCOMPARE(QDir(QDir::rootPath()).relativeFilePath(QDir::rootPath() + "Filme/A"), QString("Filme/A"));
}

void TestCatalog::scanSkipsBrokenFiles()
{
	QDir source(mDir->path());
	QVERIFY(source.mkpath("src/Urlaub 2019"));
	QVERIFY(source.mkpath("src/Urlaub_2019"));
	QImage image(300, 200, QImage::Format_RGB32);
	image.fill(Qt::blue);
	QVERIFY(image.save(source.filePath("src/Urlaub 2019/a.jpg")));
	QVERIFY(image.save(source.filePath("src/Urlaub_2019/b.jpg")));
	for(const char *name : {"src/broken.jpg", "src/broken.mkv", "src/broken.cr2"}) {
		QFile file(source.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("not what the name says");
	}

	ScanMedia scan(nullptr, mDB);
	scan.setBasePath(source.filePath("src"));
	scan.setMediaName("CD");
	scan.setType(FolderRecord::FR_CD);
	QVERIFY(scan.exec());

	QCOMPARE(count("SELECT count(*) FROM Entry"), 5);
	QCOMPARE(count("SELECT count(*) FROM Thumbnail"), 2);
	QCOMPARE(count("SELECT count(*) FROM Folder"), 3);
}

void TestCatalog::cdCatSizes()
{
	QFile file(mDir->filePath("cdcat.xml"));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write("<catalog><media name=\"M\" type=\"CD\"><directory name=\"d\">"
			   "<file name=\"a\" size=\"123 byte\"/><file name=\"b\" size=\"456\"/>"
			   "<file name=\"c\" size=\"1.50 Kb\"/><file name=\"d\" size=\"1,50 Kb\"/>"
			   "</directory></media></catalog>");
	file.close();

	CdCatImporter importer(nullptr, mDB);
	importer.setFile(file.fileName());
	QVERIFY(importer.import());
	QCOMPARE(count("SELECT filesize FROM Entry WHERE filename = 'a'"), 123);
	QCOMPARE(count("SELECT filesize FROM Entry WHERE filename = 'b'"), 456);
	QCOMPARE(count("SELECT filesize FROM Entry WHERE filename = 'c'"), 1500);
	QCOMPARE(count("SELECT filesize FROM Entry WHERE filename = 'd'"), 1500);
}

QTEST_MAIN(TestCatalog)
#include "tst_catalog.moc"
