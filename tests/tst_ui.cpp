// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "mainwin.h"
#include "previewwin.h"
#include "progresswin.h"
#include "scanwin.h"
#include "settingswin.h"
#include "testfiles.h"

#include <QComboBox>
#include <QAbstractButton>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTranslator>
#include <QTreeView>
#include <QtTest>

class TestUi : public QObject
{
	Q_OBJECT

	private slots:
		void initTestCase();
		void workflow();
		void brokenCatalogKeepsCurrent();
		void naturalSorting();
		void manyFiles();
		void cancelAndClose();
		void dialogs();

	private:
		QTemporaryDir mDir;
		QTranslator	  mTexts;

		// THUMBARIUM_SHOTS=<folder> stores pictures of the windows
		void shot(QWidget *widget, const QString &name)
		{
			const QString folder = qEnvironmentVariable("THUMBARIUM_SHOTS");
			if(!folder.isEmpty()) widget->grab().save(folder + "/" + name + ".png");
		}
		static void show(MainWin &win)
		{
			win.setAttribute(Qt::WA_DontShowOnScreen);
			win.resize(1280, 800);
			win.show();
		}
};

void TestUi::initTestCase()
{
	QStandardPaths::setTestModeEnabled(true);		// not the settings of the user
	QCoreApplication::setApplicationName("Thumbarium-Test");
	const QString language = qEnvironmentVariable("THUMBARIUM_QM");		// for pictures in another language
	if(!language.isEmpty() && mTexts.load(language)) QCoreApplication::installTranslator(&mTexts);
}

void TestUi::workflow()
{
	QDir source(mDir.filePath("Fotos"));
	QVERIFY(source.mkpath("Urlaub 2019/Strand"));
	for(int i = 0; i < 12; i++) QVERIFY(TestFiles::write(source.filePath(QString("Bild %1.jpg").arg(i)), TestFiles::encoded(TestFiles::picture(i % 3 ? 900 : 500, 600, i), "JPG")));
	QVERIFY(TestFiles::write(source.filePath("Urlaub 2019/Strand/Film am Meer 720p.avi"), TestFiles::avi(640, 360, 200, 5)));
	QVERIFY(TestFiles::write(source.filePath("defekt.jpg"), "x"));
	QVERIFY(TestFiles::write(source.filePath("liesmich.txt"), "x"));

	MainWin win;
	show(win);
	shot(&win, "0-start");
	QVERIFY(win.useCatalog(mDir.filePath("test.thumbarium"), true));

	bool done = false;
	QVERIFY(win.startJob(new ScanJob(mDir.filePath("test.thumbarium"), source.path(), "Fotos", FolderRecord::FR_HDD), [&done] { done = true; }));
	QVERIFY(!win.startJob(new ScanJob("", "", "", FolderRecord::FR_HDD)));		// one at a time
	QTRY_VERIFY_WITH_TIMEOUT(done, 30000);

	QTreeView *tree = win.findChild<QTreeView *>();
	QListView *list = win.findChild<QListView *>("files");
	const QModelIndex medium = tree->model()->index(0, 0, tree->model()->index(0, 0));
	QCOMPARE(medium.data().toString(), QString("Fotos"));

	tree->setCurrentIndex(medium);
	tree->expandAll();
	QCOMPARE(win.entries()->rowCount(), 14);
	list->setCurrentIndex(win.entries()->index(1));
	QTest::qWait(100);
	shot(&win, "1-folder");

	// a search looks into the subfolders
	win.findChild<QLineEdit *>("search")->setText("MEER");
	QTRY_COMPARE(win.entries()->rowCount(), 1);
	list->setCurrentIndex(win.entries()->index(0));
	QTest::qWait(100);
	shot(&win, "2-film");

	DataBase db;
	QVERIFY(db.init());
	db.setFile(mDir.filePath("test.thumbarium"));
	QVERIFY(db.open());
	PreviewWin preview(&db, win.entries(), 0);
	preview.setAttribute(Qt::WA_DontShowOnScreen);
	preview.show();
	shot(&preview, "3-preview");
	preview.close();

	win.findChild<QLineEdit *>("search")->clear();
	QTRY_COMPARE(win.entries()->rowCount(), 14);
}

void TestUi::brokenCatalogKeepsCurrent()
{
	MainWin win;
	show(win);
	QVERIFY(win.useCatalog(mDir.filePath("test.thumbarium"), false));
	const int rows = win.entries()->rowCount();

	// closes the error message
	QTimer closer;
	connect(&closer, &QTimer::timeout, [] { if(QWidget *box = QApplication::activeModalWidget()) box->close(); });
	closer.start(50);
	QVERIFY(TestFiles::write(mDir.filePath("broken.thumbarium"), "x"));
	QVERIFY(!win.useCatalog(mDir.filePath("broken.thumbarium"), false));
	QVERIFY(!win.useCatalog(mDir.filePath("test.thumbarium"), true));
	QCOMPARE(win.entries()->rowCount(), rows);
	QVERIFY(win.windowTitle().startsWith("test"));
}

void TestUi::naturalSorting()
{
	MainWin win;
	show(win);
	QVERIFY(win.useCatalog(mDir.filePath("test.thumbarium"), false));
	win.entries()->setFolder(FolderRecord::TopLevel, true);

	QStringList names;
	for(int i = 0; i < 12; i++) names << win.entries()->item(i).name;
	QCOMPARE(names.at(2), QString("Bild 2.jpg"));
	QCOMPARE(names.at(10), QString("Bild 10.jpg"));
}

void TestUi::manyFiles()
{
	const QString file = mDir.filePath("large.thumbarium");
	DataBase	  db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.create());
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(256, 192), "JPG");
	const DataBase::Id folder = db.resolveFolderPath("CD", "A", FolderRecord::FR_CD, true);
	QVERIFY(db.beginTransaction());
	QSqlQuery query = db.newQuery();
	query.prepare("WITH RECURSIVE n (i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 50000) INSERT INTO Entry (filename, folder, generictype, filesize, mtime) SELECT 'Bild ' || i || '.jpg', ?, 1, i, i FROM n");
	query.addBindValue(folder);
	QVERIFY(query.exec());
	query.prepare("INSERT INTO Preview (entry, kind, position, image) SELECT id, 0, 0, ? FROM Entry");
	query.addBindValue(jpeg);
	QVERIFY(query.exec());
	QVERIFY(db.commit());
	db.close();

	MainWin win;
	show(win);
	QElapsedTimer timer;
	timer.start();
	QVERIFY(win.useCatalog(file, false));
	win.entries()->setFolder(FolderRecord::TopLevel, true);
	const qint64 load = timer.restart();
	QCOMPARE(win.entries()->rowCount(), 50000);

	QListView *list = win.findChild<QListView *>("files");
	QTest::qWait(1000);
	timer.restart();
	list->grab();
	const qint64 first = timer.restart();
	list->scrollTo(win.entries()->index(40000));
	list->grab();
	const qint64 jump = timer.elapsed();
	qInfo() << "50000 files: load" << load << "ms, first page" << first << "ms, jump" << jump << "ms";
	shot(&win, "4-large");
	QVERIFY(list->visualRect(win.entries()->index(40000)).intersects(list->viewport()->rect()));
	QVERIFY(load < 5000);
	QVERIFY(jump < 2000);
}

void TestUi::cancelAndClose()
{
	QDir source(mDir.filePath("viele"));
	QVERIFY(source.mkpath("."));
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(2000, 1500), "JPG");
	for(int i = 0; i < 300; i++) QVERIFY(TestFiles::write(source.filePath(QString("%1.jpg").arg(i)), jpeg));

	const QString file = mDir.filePath("cancel.thumbarium");
	MainWin		  win;
	show(win);
	QVERIFY(win.useCatalog(file, true));

	// the cancel button
	bool	 done = false;
	ScanJob *job  = new ScanJob(file, source.path(), "A", FolderRecord::FR_FOLDER);
	Job::Result result = Job::Succeeded;
	QVERIFY(win.startJob(job, [&] { done = true; result = job->result(); }));
	QTest::qWait(400);
	ProgressWin *progress = win.findChild<ProgressWin *>();
	QVERIFY(progress != nullptr);
	shot(progress, "5-progress");
	QElapsedTimer timer;
	timer.start();
	progress->cancelJob();
	QTRY_VERIFY_WITH_TIMEOUT(done, 10000);
	QVERIFY2(timer.elapsed() < 1000, qPrintable(QString::number(timer.elapsed())));
	QCOMPARE(result, Job::Cancelled);
	QVERIFY(win.isVisible());

	// closing the window asks first, then cancels and closes
	QVERIFY(win.startJob(new ScanJob(file, source.path(), "B", FolderRecord::FR_FOLDER)));
	QTest::qWait(200);
	QTimer::singleShot(100, this, [] {
		QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
		if(box != nullptr) box->button(QMessageBox::Yes)->click();
	});
	win.close();
	QTRY_VERIFY_WITH_TIMEOUT(!win.isVisible(), 10000);

	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.open());
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("PRAGMA integrity_check") && query.next());
	QCOMPARE(query.value(0).toString(), QString("ok"));
}

void TestUi::dialogs()
{
	DataBase db;
	QVERIFY(db.init());
	db.setFile(mDir.filePath("test.thumbarium"));
	QVERIFY(db.open());

	ScanWin scan(&db);
	scan.setAttribute(Qt::WA_DontShowOnScreen);
	scan.show();
	shot(&scan, "6-scan");

	SettingsWin settings(db.getSettings());
	settings.setAttribute(Qt::WA_DontShowOnScreen);
	settings.show();
	shot(&settings, "7-settings");
}

QTEST_MAIN(TestUi)
#include "tst_ui.moc"
