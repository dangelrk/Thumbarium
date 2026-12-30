// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "namingwin.h"
#include "duplicateswin.h"
#include "appearance.h"
#include "appsettings.h"
#include "catalogjobs.h"
#include "detailpanel.h"
#include "entrydelegate.h"
#include "entrydetail.h"
#include "entrymeta.h"
#include "exportwin.h"
#include "frameswin.h"
#include "htmlexport.h"
#include "jobbar.h"
#include "mainwin.h"
#include "mediumwin.h"
#include "metawin.h"
#include "passwordwin.h"
#include "resample.h"
#include "previewwin.h"
#include "drivebox.h"
#include "jobswin.h"
#include "scanqueue.h"
#include "scanreport.h"
#include "scanwin.h"
#include "settingswin.h"
#include "statisticswin.h"
#include "tagcolorswin.h"
#include "typeselector.h"
#include "testfiles.h"
#include "unreadablewin.h"

#include <QCheckBox>
#include <QClipboard>
#include <QGuiApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QInputDialog>
#include <QProgressDialog>
#include <QPushButton>
#include <QAbstractButton>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListView>
#include <QScrollBar>
#include <QSqlError>
#include <QSlider>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QAction>
#include <QMessageBox>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTreeWidget>
#include <QWheelEvent>
#include <QStatusBar>
#include <QStyle>
#include <QTimeZone>
#include <QTimer>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTranslator>
#include <QToolButton>
#include <QTreeView>
#include <QSpinBox>
#include <QDirIterator>
#include <QRegularExpression>
#include <QPlainTextEdit>
#include <QtTest>

class TestUi : public QObject
{
	Q_OBJECT

	private slots:
		void initTestCase();
		void workflow();
		void messageHidesCount();
		void brokenCatalogKeepsCurrent();
		void naturalSorting();
		void manyFiles();
		void cancelAndClose();
		void pictureZoom();
		void pictureQuality();
		void chosenThumb();
		void tags();
		void audioTags();
		void hitsInTree();
		void treeScrolls();
		void statistics();
		void statisticsOfMedium();
		void editMedium();
		void fileTypeFilter();
		void documents();
		void password();
		void sortOrder();
		void sortByQuality();
		void duplicateFilms();
		void filmNaming();
		void duplicateSeries();
		void duplicateAlbumsAndPhotos();
		void deleteDuplicates();
		void regexSearch();
		void settingsChoices();
		void typeChoices();
		void framesDialog();
		void framesInStrip();
		void editMode();
		void exportPages();
		void exportProtected();
		void mapLinks();
		void exportDialog();
		void detailsDialog();
		void detailsInWindow();
		void unwantedQuestion();
		void dialogs();
		void aboutBox();
		void appearance();
		void closeQuestionOutlivesJob();
		void quitWhileRunning();
		void refreshQuestion();
		void jobQueue();
		void queueIsRemembered();
		void renameWhileReading();
		void renameFolder();
		void parallelMedia();
		void missingMedium();
		void unreadableList();
		void unseenProblems();
		void encryptCatalog();
		void smallerPictures();
		void menuKeys();
		void waitsForDialogs();
		void otherDiscSameDrive();
		void copyGoesOn();
		void nothingStartsWhileClosing();
		void exclusiveComesFirst();
		void oneMediumWithoutList();
		void failedIsRemembered();
		void crashWhileEntering();
		void selectionStays();
		void selectionOfRemoved();
		void selectionInBatches();
		void complexPattern();
		void copiedName();
		void renamedOrder();
		void closeAndStart();
		void discardQuestions();
		void removePictures();
		void placeIsKept();
		void compactReport();
		void otherSelection();
		void previewFollowsFile();
		void longNames();
		void smallThumbs();
		void removeIsFast();
		void moreFiles();
		void searchWhileReading();
		void catalogGoesAway();
		void placeFarDown();
		void outageInSearch();
		void refreshPart();

	private:
		QTemporaryDir mDir;
		QTranslator	  mTexts;

		// THUMBARIUM_SHOTS=<folder> stores pictures of the windows
		void shot(QWidget *widget, const QString &name)
		{
			const QString folder = qEnvironmentVariable("THUMBARIUM_SHOTS");
			if(!folder.isEmpty()) widget->grab().save(folder + "/" + name + ".png");
		}
		// catalog with files that have no previews
		bool fill(const QString &name, int files, int folders = 1)
		{
			DataBase db;
			db.setFile(mDir.filePath(name));
			if(!db.init() || !db.create() || !TestFiles::selectTypes(db) || !db.beginTransaction()) return false;
			for(int i = 0; i < folders; i++) {
				const DataBase::Id folder = db.resolveFolderPath("CD", QString("%1").arg(i, 4, 10, QChar('0')), FolderRecord::FR_CD, true);
				QSqlQuery query = db.newQuery();
				query.prepare("WITH RECURSIVE n (i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < ?) INSERT INTO Entry (filename, folder, generictype, filesize, mtime) SELECT 'Bild ' || i || '.jpg', ?, 1, i, i FROM n");
				query.addBindValue(files);
				query.addBindValue(folder);
				if(!query.exec()) return false;
			}
			return db.commit();
		}
		static void answer(int ms, QMessageBox::StandardButton button)
		{
			QTimer::singleShot(ms, qApp, [button] {
				QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
				if(box != nullptr) box->button(button)->click();
			});
		}
		// the catalog is read in the background
		static bool ready(const MainWin &win) { return QTest::qWaitFor([&win] { return !win.isLoading(); }, 20000); }
		// a new catalog that takes in everything
		static bool create(MainWin &win, const QString &file)
		{
			DataBase db;
			db.setFile(file);
			return win.useCatalog(file, true) && db.init() && db.open() && TestFiles::selectTypes(db);
		}
		static bool open(MainWin &win, const QString &file) { return win.useCatalog(file, false) && ready(win); }
		// all files of the catalog: every name has a dot
		static bool findAll(MainWin &win)
		{
			win.findChild<QLineEdit *>("search")->setText(".");
			return QTest::qWaitFor([&win] { return win.entries()->isSearch() && !win.isLoading(); }, 20000);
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
	QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);		// those of macOS do not notice what a test ticks
	const QString language = qEnvironmentVariable("THUMBARIUM_QM");		// for pictures in another language
	if(!language.isEmpty() && mTexts.load(language)) QCoreApplication::installTranslator(&mTexts);
	QVERIFY(fill("place.thumbarium", 500));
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
	QVERIFY(create(win, mDir.filePath("test.thumbarium")));

	bool done = false;
	QVERIFY(win.startJob(new ScanJob(mDir.filePath("test.thumbarium"), source.path(), "Fotos", FolderRecord::FR_HDD), [&done] { done = true; }));
	QVERIFY(!win.startJob(new ScanJob("", "", "", FolderRecord::FR_HDD)));		// one at a time
	QTRY_VERIFY_WITH_TIMEOUT(done, 30000);

	QTreeView *tree = win.findChild<QTreeView *>();
	QListView *list = win.findChild<QListView *>("files");
	QVERIFY(ready(win));
	const QModelIndex medium = tree->model()->index(0, 0, tree->model()->index(0, 0));
	QCOMPARE(medium.data().toString(), QString("Fotos"));

	tree->setCurrentIndex(medium);
	tree->expandAll();
	QTRY_COMPARE(win.entries()->rowCount(), 15);		// with one folder
	QVERIFY(win.entries()->item(0).isFolder);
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
	CatalogReader reader(db.file());
	PreviewWin preview(&reader, win.entries(), 0);
	preview.setAttribute(Qt::WA_DontShowOnScreen);
	preview.show();
	QTRY_VERIFY(!preview.findChild<PictureLabel *>()->picture().isNull());
	shot(&preview, "3-preview");
	preview.close();

	win.findChild<QLineEdit *>("search")->clear();
	QTRY_COMPARE(win.entries()->rowCount(), 15);

	// into the folder and out again
	QTRY_VERIFY(win.entries()->item(0).isFolder);
	list->setCurrentIndex(win.entries()->index(0));
	QVERIFY(QMetaObject::invokeMethod(&win, "activate"));
	QCOMPARE(tree->currentIndex().data().toString(), QString("Urlaub 2019"));
	QTRY_COMPARE(win.entries()->rowCount(), 1);
	QCOMPARE(win.entries()->item(0).name, QString("Strand"));
	QVERIFY(QMetaObject::invokeMethod(&win, "goUp"));
	QTRY_COMPARE(win.entries()->rowCount(), 15);
}

// After refreshing, the job bar disappears while the result is shown: the number
// of files must not appear on top of it
void TestUi::messageHidesCount()
{
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));

	QStatusBar *bar	  = win.statusBar();
	QLabel	   *count = bar->findChild<QLabel *>("count");
	JobBar	   *jobs  = win.findChild<JobBar *>();
	const auto	readable = [count] { return count->isVisible() && !count->text().isEmpty(); };
	QTRY_VERIFY(readable());
	const QString text = count->text();

	ScanJob job(mDir.filePath("place.thumbarium"), mDir.path(), "Fotos", FolderRecord::FR_HDD);
	jobs->start(&job, true, "Fotos");
	QTest::qWait(100);
	const int height = bar->height();
	jobs->finish(&job);
	jobs->offer(QString(), QString());
	bar->showMessage("Refreshed");
	QTest::qWait(100);
	QCOMPARE(bar->currentMessage(), QString("Refreshed"));
	QVERIFY(bar->height() < height);		// this is what brings it back
	QVERIFY(!readable());

	bar->clearMessage();
	QTRY_VERIFY(readable());
	QCOMPARE(count->text(), text);
}

void TestUi::brokenCatalogKeepsCurrent()
{
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("test.thumbarium")));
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
	QVERIFY(open(win, mDir.filePath("test.thumbarium")));
	QVERIFY(findAll(win));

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
	QVERIFY(open(win, file));
	QVERIFY(findAll(win));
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
	QVERIFY(create(win, file));

	// the cancel button
	QVERIFY(ready(win));
	bool	 done = false;
	ScanJob *job  = new ScanJob(file, source.path(), "A", FolderRecord::FR_FOLDER);
	Job::Result result = Job::Succeeded;
	QVERIFY(win.startJob(job, [&] { done = true; result = job->result(); }));
	QTest::qWait(400);
	JobBar *progress = win.findChild<JobBar *>();
	QVERIFY(progress->isRunning());
	QVERIFY(progress->isVisible());
	QVERIFY(win.entries()->rowCount() > 0);		// the medium is there already
	shot(&win, "5-progress");
	QElapsedTimer timer;
	timer.start();
	progress->cancelJob();
	QTRY_VERIFY_WITH_TIMEOUT(done, 10000);
	QVERIFY2(timer.elapsed() < 1000, qPrintable(QString::number(timer.elapsed())));
	QCOMPARE(result, Job::Cancelled);
	QVERIFY(win.isVisible());

	// it goes on where it stopped
	QVERIFY(!progress->isRunning());
	QTRY_VERIFY(progress->isVisible());
	shot(&win, "5-unfinished");
	progress->findChild<QToolButton *>()->click();
	QVERIFY(progress->isRunning());
	QTRY_VERIFY_WITH_TIMEOUT(!progress->isRunning(), 60000);
	QTest::qWait(500);
	QVERIFY(!progress->isVisible());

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

void TestUi::pictureZoom()
{
	PictureLabel label;
	label.resize(400, 400);
	QPixmap picture(100, 50);
	picture.fill(Qt::red);
	label.setPicture(picture);
	QCOMPARE(label.target(), QRectF(0, 100, 400, 200));		// fills the width
	label.setEnlarge(false);
	QCOMPARE(label.target().size() * label.devicePixelRatioF(), QSizeF(100, 50));
	label.setEnlarge(true);

	// the wheel only where it is wanted, and around the mouse pointer
	const auto wheel = [&label](const QPointF &at, int delta) {
		QWheelEvent event(at, label.mapToGlobal(at), QPoint(), QPoint(0, delta), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
		QApplication::sendEvent(&label, &event);
	};
	wheel(QPointF(300, 200), 120);
	QVERIFY(label.isFitted());
	label.setZoomable(true);
	label.setZoom(4.0 * label.devicePixelRatioF());		// 16 is the most, also on a screen with double resolution
	const QPointF at(300, 220);
	const QRectF  before = label.target();
	wheel(at, 120);
	const QRectF after = label.target();
	QVERIFY(after.width() > before.width());
	QVERIFY(qAbs((at.x() - before.x()) / before.width() - (at.x() - after.x()) / after.width()) < 0.001);
	for(int i = 0; i < 50; i++) wheel(at, 120);
	QVERIFY(label.zoom() <= 16.0);
	for(int i = 0; i < 80; i++) wheel(at, -120);
	QVERIFY(label.zoom() >= 0.05);

	// dragging stops at the edge
	label.setZoom(8.0 * label.devicePixelRatioF());
	QTest::mousePress(&label, Qt::LeftButton, Qt::NoModifier, QPoint(10, 200));
	QMouseEvent move(QEvent::MouseMove, QPointF(5000, 200), label.mapToGlobal(QPointF(5000, 200)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(&label, &move);
	QVERIFY(qAbs(label.target().x()) < 0.01);

	label.setZoom(1.0);
	QCOMPARE(label.target().size() * label.devicePixelRatioF(), QSizeF(100, 50));
	label.fit();
	QCOMPARE(label.target(), QRectF(0, 100, 400, 200));
}

void TestUi::pictureQuality()
{
	QImage noise(301, 201, QImage::Format_RGB32);
	quint32 seed = 1;
	for(int y = 0; y < noise.height(); y++) {
		for(int x = 0; x < noise.width(); x++) {
			seed = seed * 1664525 + 1013904223;
			noise.setPixel(x, y, qRgb(seed >> 24, seed >> 16 & 255, seed >> 8 & 255));
		}
	}
	// real size: exactly the same pixels, also on the screen
	QCOMPARE(resample(noise, QRectF(noise.rect()), noise.size()), noise);
	PictureLabel label;
	label.resize(400, 400);
	label.setPicture(QPixmap::fromImage(noise));
	label.setZoom(1.0);
	const QImage screen = label.grab().toImage().convertToFormat(QImage::Format_RGB32);
	if(label.devicePixelRatioF() == 1.0) QCOMPARE(screen.copy(QRect(QPoint(qRound(label.target().x()), qRound(label.target().y())), noise.size())), noise);

	// one colour stays one colour, up to the edges
	QImage flat(50, 40, QImage::Format_RGB32);
	flat.fill(QColor(200, 100, 50));
	for(const QSize &size : {QSize(333, 217), QSize(7, 5), QSize(1, 1)}) {
		const QImage result = resample(flat, QRectF(flat.rect()), size);
		QCOMPARE(result.size(), size);
		for(int y = 0; y < size.height(); y++) for(int x = 0; x < size.width(); x++) QCOMPARE(result.pixel(x, y), flat.pixel(0, 0));
	}

	// fine stripes become grey instead of new stripes
	QImage stripes(900, 60, QImage::Format_RGB32);
	for(int y = 0; y < stripes.height(); y++) for(int x = 0; x < stripes.width(); x++) stripes.setPixel(x, y, (x % 2) ? 0xffffffff : 0xff000000);
	const QImage grey = resample(stripes, QRectF(stripes.rect()), QSize(271, 18));
	for(int x = 5; x < grey.width() - 5; x++) QVERIFY2(qAbs(qRed(grey.pixel(x, 9)) - 127) < 12, qPrintable(QString::number(qRed(grey.pixel(x, 9)))));

	// a part is what the whole has there
	const QImage whole = resample(noise, QRectF(noise.rect()), QSize(602, 402));
	QCOMPARE(resample(noise, QRectF(50, 50, 100, 80), QSize(200, 160)), whole.copy(100, 100, 200, 160));

	const QImage photo = noise.scaled(800, 600);
	QElapsedTimer timer;
	timer.start();
	resample(photo, QRectF(photo.rect()), QSize(1150, 862));
	const qint64 fast = timer.restart();
	resample(photo, QRectF(photo.rect()), QSize(2560, 1440));
	qInfo() << "1 million pixels in" << fast << "ms, 2560 x 1440 in" << timer.elapsed() << "ms";

	// large ones are drawn at once and well a moment later
	label.resize(1800, 1200);
	label.setPicture(QPixmap::fromImage(photo));
	label.fit();
	const QImage quick = label.grab().toImage();
	QTest::qWait(400);
	QVERIFY(label.grab().toImage() != quick);
}

void TestUi::chosenThumb()
{
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("test.thumbarium")));
	QVERIFY(findAll(win));
	int row = 0;
	while(win.entries()->item(row).type != FileType::GT_VIDEO) row++;
	QListView *list = win.findChild<QListView *>("files");
	list->setCurrentIndex(win.entries()->index(row));

	PreviewView *view  = win.findChild<DetailPanel *>()->preview();
	QListWidget *strip = view->findChild<QListWidget *>();
	const auto	 thumb = [&] { return win.entries()->index(row).data(Qt::DecorationRole).value<QPixmap>().toImage(); };
	QTRY_VERIFY(!thumb().isNull());
	const QImage first = thumb();
	QTRY_VERIFY(view->chooseAction()->isEnabled());
	strip->setCurrentRow(9);
	view->chooseAction()->trigger();
	QVERIFY(!view->chooseAction()->isEnabled());
	QTRY_VERIFY(!thumb().isNull() && (thumb() != first));
	QTest::qWait(50);
	shot(&win, "10-chosen");

	// still there after opening the catalog again
	const QImage chosen = thumb();
	QVERIFY(open(win, mDir.filePath("test.thumbarium")));
	QVERIFY(findAll(win));
	QTRY_COMPARE(thumb(), chosen);
	list->setCurrentIndex(win.entries()->index(row));
	QTRY_COMPARE(strip->currentRow(), 9);

	// the large preview with its buttons
	DataBase db;
	QVERIFY(db.init());
	db.setFile(mDir.filePath("test.thumbarium"));
	QVERIFY(db.open());
	CatalogReader reader(db.file());
	PreviewWin preview(&reader, win.entries(), row, [](DataBase::Id, qint64) {});
	preview.setAttribute(Qt::WA_DontShowOnScreen);
	preview.show();
	QTRY_VERIFY(!preview.findChild<PictureLabel *>()->picture().isNull());
	shot(&preview, "11-zoom");


	// a small picture has its real size, unless it shall fill the window
	{
		PictureLabel *picture = preview.findChild<PictureLabel *>();
		QCheckBox	 *fill	  = preview.findChild<QCheckBox *>("fill");
		preview.resize(1400, 1100);
		QVERIFY(picture->picture().width() < picture->width());
		QVERIFY(!fill->isChecked());
		QCOMPARE(picture->zoom(), 1.0);
		fill->setChecked(true);
		QVERIFY(picture->zoom() > 1.0);
		QVERIFY(AppSettings().value("enlargeInWindow").toBool());
		fill->setChecked(false);
		QCOMPARE(picture->zoom(), 1.0);
	}
	preview.close();

	// The keys do the same as the buttons, although the strip of the film has the focus.
	// They need an active window, and that must not pop up on a real screen.
	if(QGuiApplication::platformName() != "offscreen") return;
	preview.setAttribute(Qt::WA_DontShowOnScreen, false);
	preview.show();
	QListWidget *frames = preview.findChild<QListWidget *>();
	preview.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&preview));
	QTRY_VERIFY(frames->count() > 2);
	frames->setFocus();
	const DataBase::Id film = preview.entry();
	const int		   shown = frames->currentRow(), other = (shown > 0) ? -1 : 1;
	QTest::keyClick(frames, (other < 0) ? Qt::Key_Left : Qt::Key_Right, Qt::ControlModifier);
	QCOMPARE(frames->currentRow(), shown + other);
	QCOMPARE(preview.entry(), film);
	const bool last = (row + 1 >= win.entries()->rowCount());
	QVERIFY(win.entries()->fileCount() > 1);
	QTest::keyClick(frames, last ? Qt::Key_Left : Qt::Key_Right);
	QCOMPARE(preview.entry(), win.entries()->item(last ? row - 1 : row + 1).id);
	QTest::keyClick(&preview, last ? Qt::Key_Right : Qt::Key_Left);
	QCOMPARE(preview.entry(), film);
	QTRY_VERIFY(frames->count() > 2);
	QTest::keyClick(frames, Qt::Key_Escape);
	QVERIFY(!preview.isVisible());
}

void TestUi::tags()
{
	QCOMPARE(Tags::resolutionName(720, 576), QString("SD"));
	QCOMPARE(Tags::resolutionName(1024, 576), QString("SD"));		// PAL, wide
	QCOMPARE(Tags::resolutionName(1280, 534), QString("720p"));
	QCOMPARE(Tags::resolutionName(960, 720), QString("720p"));
	QCOMPARE(Tags::resolutionName(1920, 800), QString("1080p"));
	QCOMPARE(Tags::resolutionName(1440, 1080), QString("1080p"));
	QCOMPARE(Tags::resolutionName(1080, 1920), QString("1080p"));
	QCOMPARE(Tags::resolutionName(2560, 1440), QString("1440p"));
	QCOMPARE(Tags::resolutionName(3840, 1600), QString("4K"));
	QCOMPARE(Tags::resolutionName(0, 0), QString());

	EntryModel::Item item;
	item.name	= "Star Trek.mkv";
	item.type	= FileType::GT_VIDEO;
	item.codec	= "hevc";
	item.width	= 1920;
	item.height = 1080;
	QCOMPARE(Tags::of(item), (QList<Tag>{{Tag::Type, "MKV"}, {Tag::Codec, "H.265"}, {Tag::Resolution, "1080p"}}));
	item	   = EntryModel::Item();
	item.name  = "a.jpeg";
	item.type  = FileType::GT_IMAGE;
	item.codec = "jpeg";
	QCOMPARE(Tags::of(item), (QList<Tag>{{Tag::Type, "JPG"}}));

	const Tag tag{Tag::Codec, "H.264"};
	Tags::setColor(tag, Qt::yellow);
	QCOMPARE(Tags::color(tag), QColor(Qt::yellow));
	QCOMPARE(AppSettings().value("tagColors/codec-H.264").toString(), QString("#ffff00"));
	TagColorsWin window({{Tag::Codec, "XYZ"}});
	window.setAttribute(Qt::WA_DontShowOnScreen);
	window.show();
	shot(&window, "12-colours");
	Tags::setColor(tag, QColor());
	QCOMPARE(Tags::color(tag), Tags::defaultColor(tag));
	QVERIFY(!AppSettings().contains("tagColors/codec-H.264"));
}

void TestUi::audioTags()
{
	const QString both = "ac3 eng 5.1(side), dts ger 5.1(side), aac deu stereo";
	QCOMPARE(Tags::audioCodec(both, "de"), QString("dts"));
	QCOMPARE(Tags::audioCodec(both, "en"), QString("ac3"));
	QCOMPARE(Tags::audioCodec(both, "fr"), QString("ac3"));		// there is none
	QCOMPARE(Tags::audioCodec(both, QString()), QString("ac3"));
	QCOMPARE(Tags::audioCodec("mp3 stereo", "de"), QString("mp3"));
	QCOMPARE(Tags::audioCodec("mp3 eng stereo, opus de-AT mono", "de"), QString("opus"));
	QCOMPARE(Tags::audioCodec(QString(), "de"), QString());
	QCOMPARE(Tags::audioName("eac3"), QString("E-AC3"));
	QCOMPARE(Tags::audioName("pcm_s16le"), QString("PCM"));

	// from bad to good
	int before = -1;
	for(const char *tracks : {"", "wmav2 stereo", "mp3 deu stereo", "aac deu stereo", "aac deu 5.1", "ac3 deu stereo", "ac3 deu 5.1(side)", "dts deu 5.1(side)", "dts deu 7.1", "truehd deu 7.1"}) {
		const int rank = Tags::audioRank(tracks, "de");
		QVERIFY2(rank > before, tracks);
		before = rank;
	}
	QVERIFY(Tags::audioRank(both, "de") > Tags::audioRank(both, "en"));
	QCOMPARE(Tags::audioRank("aac 4 channels", "de"), Tags::audioRank("aac 3.1", "de"));
	QCOMPARE(Tags::audioRank("mp3", "de"), 200);

	EntryModel::Item item;
	item.name  = "Film.mkv";
	item.type  = FileType::GT_VIDEO;
	item.audio = both;
	MainWin win;
	QMenu  *menu	= win.findChild<QMenu *>("audioLanguage");
	const auto pick = [menu](const QString &code) {
		const auto actions = menu->actions();
		for(QAction *action : actions) if(action->isCheckable() && (action->data().toString() == code)) action->trigger();
	};
	pick("de");
	QCOMPARE(AppSettings().value("audioLanguage").toString(), QString("de"));
	QVERIFY(Tags::of(item).contains(Tag{Tag::Audio, "DTS"}));
	pick(QString());
	QCOMPARE(Tags::audioLanguage(), QString());
	QVERIFY(Tags::of(item).contains(Tag{Tag::Audio, "AC3"}));
	Tags::setAudioLanguage("nb");		// what a Norwegian system says
	QCOMPARE(Tags::audioLanguage(), QString("no"));
	pick("de");

	// the catalog has it
	const QString file = mDir.filePath("sound.thumbarium");
	QVERIFY(fill("sound.thumbarium", 1));
	{
		DataBase db;
		db.setFile(file);
		QVERIFY(db.init() && db.open());
		QSqlQuery query = db.newQuery();
		QVERIFY(query.exec("UPDATE Entry SET filename = 'Film.mkv', generictype = 3"));
		QVERIFY(query.exec("INSERT INTO Detail (entry, codec, width, height, audio, title) SELECT id, 'hevc', 1920, 1080, '" + both + "', 'Abspann' FROM Entry"));
	}
	show(win);
	QVERIFY(open(win, file));
	win.findChild<QLineEdit *>("search")->setText("abspann");		// the title is still found
	QTRY_COMPARE(win.entries()->rowCount(), 1);
	QTRY_VERIFY(win.entries()->isSearch() && !win.isLoading());
	QCOMPARE(Tags::of(win.entries()->item(0)), (QList<Tag>{{Tag::Type, "MKV"}, {Tag::Codec, "H.265"}, {Tag::Resolution, "1080p"}, {Tag::Audio, "DTS"}}));
	QTest::qWait(100);
	shot(&win, "12-sound");
}

void TestUi::hitsInTree()
{
	QVERIFY(fill("hits.thumbarium", 20, 3));
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("hits.thumbarium")));
	QTreeView *tree = win.findChild<QTreeView *>();
	QLineEdit *search = win.findChild<QLineEdit *>("search");
	tree->expandAll();
	const auto place = [tree](int folder) {		// -1: the medium
		const QModelIndex medium = tree->model()->index(0, 0, tree->model()->index(0, 0));
		return (folder < 0) ? medium : tree->model()->index(folder, 0, medium);
	};
	const auto hits = [&place](int folder) { return place(folder).data(FolderModel::HitsRole).toInt(); };
	QVERIFY(!place(-1).data(FolderModel::HitsRole).isValid());

	win.entries()->setLimit(5);		// counts all of them nevertheless
	search->setText("Bild 1");		// 1, 10 to 19
	QTRY_COMPARE(hits(-1), 33);
	QCOMPARE(tree->model()->index(0, 0).data(FolderModel::HitsRole).toInt(), 33);
	QCOMPARE(hits(0), 11);
	QCOMPARE(place(-1).data().toString(), QString("CD"));		// others use the name
	QVERIFY(tree->isExpanded(place(-1)));
	QTest::qWait(100);
	shot(&win, "13-hits");

	// they stay when one of the folders is looked at
	tree->setCurrentIndex(place(1));
	QVERIFY(ready(win));
	QCOMPARE(hits(-1), 33);
	QCOMPARE(hits(0), 11);

	search->setText("Bild 20");
	QTRY_COMPARE(hits(-1), 3);
	search->setText("(");
	QTRY_VERIFY(!place(-1).data(FolderModel::HitsRole).isValid());
	search->setText("Bild 2");
	QTRY_COMPARE(hits(2), 2);

	// somebody entered details meanwhile
	search->setText("Oma");
	QTRY_VERIFY(!place(-1).data(FolderModel::HitsRole).isValid() && !win.entries()->isCounting() && !win.isLoading());
	{
		DataBase db;
		db.setFile(mDir.filePath("hits.thumbarium"));
		QVERIFY(db.init() && db.open());
		QSqlQuery query = db.newQuery();
		QVERIFY2(query.exec("INSERT INTO Detail (entry, codec, title) SELECT min(id), 'jpeg', 'Oma' FROM Entry"), qPrintable(query.lastError().text()));
	}
	win.entries()->recount();
	QTRY_COMPARE(hits(-1), 1);
	search->clear();
	QTRY_VERIFY(!place(-1).data(FolderModel::HitsRole).isValid());
}

void TestUi::treeScrolls()
{
	DataBase db;
	QVERIFY(db.init());
	db.setFile(mDir.filePath("tree.thumbarium"));
	QVERIFY(db.create());
	db.resolveFolderPath("CD", QString("Ein sehr langer Ordnername ").repeated(6).trimmed(), FolderRecord::FR_CD, true);

	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("tree.thumbarium")));
	QTreeView *tree = win.findChild<QTreeView *>();
	tree->expandAll();
	QTest::qWait(100);
	shot(&win, "13-tree");
	QVERIFY(tree->horizontalScrollBar()->isVisible());
	QVERIFY(tree->verticalScrollBar()->isVisible() || tree->style()->styleHint(QStyle::SH_ScrollBar_Transient, nullptr, tree->verticalScrollBar()));		// macOS shows it only while scrolling
	QVERIFY(tree->horizontalScrollBar()->maximum() > 0);
}

void TestUi::statistics()
{
	DataBase db;
	QVERIFY(db.init());
	db.setFile(mDir.filePath("test.thumbarium"));
	QVERIFY(db.open());
	const StatisticsWin::Data data = StatisticsWin::collect(&db);
	QVERIFY(data.ok);
	QCOMPARE(data.media, 1);
	QCOMPARE(data.folders, 2);
	QCOMPARE(data.all.files, 15);
	QCOMPARE(data.photos.files, 13);
	QCOMPARE(data.films.files, 1);
	QCOMPARE(data.films.duration, 40000);
	QCOMPARE(data.documents.files, 1);		// a text
	QCOMPARE(data.other.files, 0);
	QCOMPARE(data.unreadable, 1);
	QCOMPARE(data.photos.size + data.films.size + data.documents.size, data.all.size);
	QCOMPARE(data.perMedium.size(), 1);
	QCOMPARE(data.perMedium.constFirst().sum.files, data.all.files);

	StatisticsWin window(db.file());
	window.setAttribute(Qt::WA_DontShowOnScreen);
	window.show();
	QTRY_COMPARE(window.findChildren<QTreeWidget *>().constFirst()->topLevelItemCount(), 1);
	shot(&window, "14-statistics");
	window.findChild<QTabWidget *>()->setCurrentIndex(2);
	shot(&window, "15-types");
}

void TestUi::statisticsOfMedium()
{
	const QString file = mDir.filePath("two.thumbarium");
	DataBase	  db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.create());
	const DataBase::Id a = db.resolveFolderPath("A", "x/y", FolderRecord::FR_CD, true);
	const DataBase::Id b = db.resolveFolderPath("B", "z", FolderRecord::FR_DVD, true);
	QSqlQuery		   query = db.newQuery();
	QVERIFY(query.exec(QString("INSERT INTO Entry (filename, folder, generictype, filesize, mtime, status) VALUES ('1.jpg', %1, 1, 10, 1, 0), ('2.mkv', %1, 3, 20, 1, 3), ('3.jpg', %2, 1, 40, 1, 0)").arg(a).arg(b)));
	QVERIFY(query.exec("INSERT INTO Preview (entry, kind, position, image) SELECT id, 0, 0, zeroblob(id * 100) FROM Entry"));

	FolderRecord folder(&db);
	QVERIFY(folder.load(a));
	QVERIFY(folder.load(folder.getParent()));
	const StatisticsWin::Data one = StatisticsWin::collect(&db, folder.getParent());
	QVERIFY(one.ok);
	QCOMPARE(one.media, 1);
	QCOMPARE(one.folders, 2);
	QCOMPARE(one.all.files, 2);
	QCOMPARE(one.all.size, 30);
	QCOMPARE(one.unreadable, 1);
	QCOMPARE(one.previews, 2);
	QCOMPARE(one.previewBytes, 300);
	const StatisticsWin::Data all = StatisticsWin::collect(&db);
	QCOMPARE(all.media, 2);
	QCOMPARE(all.folders, 3);
	QCOMPARE(all.all.files, 3);
	QCOMPARE(all.previewBytes, 600);

	StatisticsWin window(db.file(), folder.getParent(), "A");
	QVERIFY(window.windowTitle().endsWith(": A"));
	QCOMPARE(window.findChild<QTabWidget *>()->count(), 4);
	window.setAttribute(Qt::WA_DontShowOnScreen);
	window.show();
	shot(&window, "16-medium-statistics");
}

void TestUi::editMedium()
{
	const QString file = mDir.filePath("two.thumbarium");
	MainWin		  win;
	show(win);
	QVERIFY(open(win, file));
	QTreeView *tree = win.findChild<QTreeView *>();
	tree->setCurrentIndex(tree->model()->index(0, 0, tree->model()->index(0, 0)));
	QCOMPARE(tree->currentIndex().data().toString(), QString("A"));

	// through the menu, as the user does it
	const auto edit = [&](const QString &name, int type, bool taken = false) {
		QTimer::singleShot(100, &win, [this, name, type, taken] {
			MediumWin *dialog = qobject_cast<MediumWin *>(QApplication::activeModalWidget());
			if(dialog == nullptr) return;
			dialog->findChild<QLineEdit *>()->setText(name);
			QComboBox *box = dialog->findChild<QComboBox *>();
			box->setCurrentIndex(box->findData(type));
			shot(dialog, "17-medium");
			if(taken) answer(100, QMessageBox::Ok);
			dialog->accept();
			if(dialog->isVisible()) dialog->reject();
		});
		return QMetaObject::invokeMethod(&win, "editMedium");
	};
	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.open());
	const auto type = [&](const QString &name) {
		QSqlQuery query = db.newQuery();
		query.prepare("SELECT type FROM Folder WHERE parent IS NULL AND name = ?");
		query.addBindValue(name);
		return (query.exec() && query.next()) ? query.value(0).toInt() : -1;
	};

	QVERIFY(edit("B", FolderRecord::FR_HDD, true));
	QCOMPARE(type("A"), int(FolderRecord::FR_CD));
	QCOMPARE(type("B"), int(FolderRecord::FR_DVD));

	QVERIFY(edit(" Neuer Name ", FolderRecord::FR_HDD));
	QCOMPARE(type("Neuer Name"), int(FolderRecord::FR_HDD));
	QCOMPARE(type("A"), -1);
	QTRY_COMPARE(tree->currentIndex().data().toString(), QString("Neuer Name"));		// still selected
	QVERIFY(edit("Neuer Name", FolderRecord::FR_FLASH));							// only the type
	QCOMPARE(type("Neuer Name"), int(FolderRecord::FR_FLASH));
}

void TestUi::fileTypeFilter()
{
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("test.thumbarium")));
	QComboBox *type = win.findChild<QComboBox *>("type");
	QTRY_VERIFY(type->findData("JPG") > 0);
	QVERIFY(type->findData("TXT") > type->findData("AVI"));

	// a filter also looks into the folders
	QCOMPARE(win.entries()->rowCount(), 1);
	QVERIFY(win.entries()->item(0).isFolder);
	type->setCurrentIndex(type->findData("AVI"));
	QVERIFY(ready(win));
	QCOMPARE(win.entries()->rowCount(), 1);
	QCOMPARE(win.entries()->item(0).type, FileType::GT_VIDEO);
	type->setCurrentIndex(type->findData("JPG"));
	QTRY_COMPARE(win.entries()->rowCount(), 13);
	shot(&win, "18-filter");

	// a catalog without this type shows all files again
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));
	QCOMPARE(type->currentData().toString(), QString("JPG"));
	QTRY_VERIFY(type->findData("AVI") < 0);
	QVERIFY(open(win, mDir.filePath("test.thumbarium")));
	QTRY_VERIFY(type->findData("AVI") > 0);
	type->setCurrentIndex(type->findData("AVI"));
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));
	QTRY_COMPARE(type->currentIndex(), 0);
}

void TestUi::documents()
{
	const QString file = mDir.filePath("documents.thumbarium");
	QDir		  source(mDir.filePath("Papiere"));
	QVERIFY(source.mkpath("."));
	QVERIFY(TestFiles::write(source.filePath("Rechnung.pdf"), TestFiles::pdf(12, 595, 842)));
	QVERIFY(TestFiles::write(source.filePath("Bild.jpg"), TestFiles::encoded(TestFiles::picture(400, 300), "JPG")));
	const QByteArray page = TestFiles::encoded(TestFiles::picture(600, 900), "JPG");
	QVERIFY(TestFiles::write(source.filePath("Heft.cbr"), TestFiles::rar5({{"1.jpg", page}, {"2.jpg", page}})));

	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	bool done = false;
	QVERIFY(win.startJob(new ScanJob(file, source.path(), "Papiere", FolderRecord::FR_FOLDER), [&done] { done = true; }));
	QTRY_VERIFY(done);
	QTreeView *tree = win.findChild<QTreeView *>();
	QVERIFY(ready(win));
	tree->setCurrentIndex(tree->model()->index(0, 0, tree->model()->index(0, 0)));
	QTRY_COMPARE(win.entries()->rowCount(), 3);

	QComboBox *type = win.findChild<QComboBox *>("type");
	QTRY_VERIFY(type->findData("PDF") > 0);
	QTest::qWait(300);
	shot(&win, "19-pages");
	type->setCurrentIndex(EntryModel::Comics);
	QCOMPARE(type->currentText(), QString("Comics"));
	QTRY_COMPARE(win.entries()->rowCount(), 1);
	QCOMPARE(win.entries()->item(0).name, QString("Heft.cbr"));
	QCOMPARE(EntryDelegate::badge(win.entries()->item(0)), QString("2 p."));
	// the title, and only then the type
	type->setCurrentIndex(EntryModel::AllFiles);
	win.findChild<QLineEdit *>("search")->setText("Ein Titel");
	QTRY_VERIFY((win.entries()->rowCount() == 1) && (win.entries()->item(0).name == "Rechnung.pdf"));
	QCOMPARE(EntryDelegate::badge(win.entries()->item(0)), QString("12 p."));
	win.findChild<QLineEdit *>("search")->clear();
	type->setCurrentIndex(EntryModel::Documents);
	QTRY_COMPARE(win.entries()->rowCount(), 1);
	QCOMPARE(win.entries()->item(0).name, QString("Rechnung.pdf"));
	QTRY_VERIFY(!win.entries()->index(0).data(Qt::DecorationRole).value<QPixmap>().isNull());
	win.findChild<QListView *>("files")->setCurrentIndex(win.entries()->index(0));
	QTest::qWait(100);
	shot(&win, "19-document");
	QString text;
	const QList<QLabel *> labels = win.findChild<DetailPanel *>()->findChildren<QLabel *>();
	for(const QLabel *label : labels) text += label->text();
	for(const char *expected : {"12", "A4", "210 x 297 mm", "Ein Titel"}) QVERIFY2(text.contains(expected), expected);

	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.open());
	QCOMPARE(StatisticsWin::collect(&db).documents.files, 1);
	QCOMPARE(StatisticsWin::collect(&db).comics.files, 1);
	db.close();

	HtmlExport::Options options;
	options.folder = mDir.path();
	options.title  = "Papierseiten";
	HtmlExport job(file, options);
	job.start();
	job.wait();
	QString all;
	QDirIterator it(QFileInfo(job.startPage()).path(), {"folder*.html"}, QDir::Files, QDirIterator::Subdirectories);
	while(it.hasNext()) {
		QFile html(it.next());
		QVERIFY(html.open(QIODevice::ReadOnly));
		all += QString::fromUtf8(html.readAll());
	}
	QVERIFY(all.contains("<i>12 p.</i>"));
	QVERIFY(all.contains("<i>2 p.</i>"));
}

void TestUi::password()
{
	PasswordWin window(PasswordWin::NewCatalog);
	window.setAttribute(Qt::WA_DontShowOnScreen);
	window.show();
	QPushButton *ok = nullptr;
	const QList<QPushButton *> buttons = window.findChildren<QPushButton *>();
	for(QPushButton *button : buttons) if(button->isDefault()) ok = button;
	QVERIFY(ok != nullptr);
	QVERIFY(ok->isEnabled());					// not encrypted is fine as well
	QVERIFY(window.password().isEmpty());
	for(const PasswordWin::Mode mode : {PasswordWin::NewCatalog, PasswordWin::Change, PasswordWin::Encrypt, PasswordWin::EncryptAll}) {
		PasswordWin any(mode);
		any.setAttribute(Qt::WA_DontShowOnScreen);
		any.show();
		const QList<QLabel *> labels = any.findChildren<QLabel *>();
		for(const QLabel *label : labels) if(label->wordWrap()) QVERIFY(label->height() >= label->heightForWidth(label->width()));		// all of it can be read
		QCOMPARE(any.findChild<QLineEdit *>("old") != nullptr, (mode == PasswordWin::Change) || (mode == PasswordWin::EncryptAll));
		shot(&any, QString("20-password-%1").arg(mode));
	}
	window.findChild<QCheckBox *>()->setChecked(true);
	shot(&window, "20-password");
	QVERIFY(!ok->isEnabled());
	window.findChild<QLineEdit *>("first")->setText("geheim123");
	QVERIFY(!ok->isEnabled());
	window.findChild<QLineEdit *>("second")->setText("geheim123");
	QVERIFY(ok->isEnabled());
	QCOMPARE(window.password(), QString("geheim123"));

	const QString file = mDir.filePath("locked.thumbarium");
	{
		MainWin win;
		show(win);
		QVERIFY(win.useCatalog(file, true, "geheim123"));
		QVERIFY(open(win, file));		// still known
	}

	// first the wrong one, then the right one
	MainWin win;
	show(win);
	QStringList answers = {"falsch", "geheim123"};
	QTimer		typist;
	connect(&typist, &QTimer::timeout, qApp, [&answers] {
		QInputDialog *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
		if(dialog == nullptr) return;
		if(answers.isEmpty()) {
			dialog->reject();
			return;
		}
		dialog->setTextValue(answers.takeFirst());
		dialog->accept();
	});
	typist.start(50);
	QVERIFY(open(win, file));
	QVERIFY(answers.isEmpty());
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));
	QVERIFY(!win.useCatalog(file, false));			// forgotten with closing, and cancelled now
	QVERIFY(win.windowTitle().startsWith("place"));
}

void TestUi::regexSearch()
{
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));
	QTreeView *tree = win.findChild<QTreeView *>();
	tree->setCurrentIndex(tree->model()->index(0, 0));
	QLineEdit *search = win.findChild<QLineEdit *>("search");
	QAction	  *regex  = win.findChild<QAction *>("regex");
	QLabel	  *hint	  = win.findChild<QLabel *>("hint");

	// "Bild 1.jpg" to "Bild 500.jpg"
	const QString pattern = "^bild [1-3]\\d\\.JPG$";
	search->setText(pattern);
	QTRY_VERIFY(win.entries()->isSearch() && !win.isLoading());
	QCOMPARE(win.entries()->rowCount(), 0);		// as plain text
	regex->setChecked(true);
	QTRY_COMPARE(win.entries()->rowCount(), 30);
	shot(&win, "21-regex");
	search->setText("bild (1|2)\\.");
	QTRY_COMPARE(win.entries()->rowCount(), 2);

	search->setText("bild (1");		// not finished yet
	QTRY_VERIFY(!win.entries()->filterError().isEmpty());
	QCOMPARE(win.entries()->rowCount(), 0);
	QVERIFY(!hint->isHidden());
	QVERIFY2(hint->text().contains(win.entries()->filterError()), qPrintable(hint->text()));
	search->setText(" ");
	QTRY_VERIFY(win.entries()->filterError().isEmpty());

	// plain text again: a dot is only a dot
	regex->setChecked(false);
	search->setText("Bild.1");
	QTest::qWait(400);
	QCOMPARE(win.entries()->rowCount(), 0);
}

void TestUi::sortOrder()
{
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));
	QVERIFY(findAll(win));
	QToolButton	 *order	 = win.findChild<QToolButton *>("order");
	const QString before = order->text();
	QCOMPARE(win.entries()->item(0).name, QString("Bild 1.jpg"));
	order->click();
	QCOMPARE(win.entries()->item(0).name, QString("Bild 500.jpg"));
	QVERIFY(order->text() != before);
	win.findChild<QComboBox *>("sort")->setCurrentIndex(EntryModel::SortSize);
	QCOMPARE(win.entries()->item(0).size, 500);
	order->click();
	QCOMPARE(win.entries()->item(0).size, 1);
	QCOMPARE(order->text(), before);
}

void TestUi::sortByQuality()
{
	const QString file = mDir.filePath("quality.thumbarium");
	QVERIFY(fill("quality.thumbarium", 4));
	{
		DataBase db;
		db.setFile(file);
		QVERIFY(db.init() && db.open());
		QSqlQuery query = db.newQuery();
		QVERIFY(query.exec("UPDATE Entry SET generictype = 3"));
		QVERIFY(query.exec("DELETE FROM Detail"));
		// 4 has not been read
		QVERIFY(query.exec("INSERT INTO Detail (entry, codec, width, height, audio) SELECT id, CASE filename WHEN 'Bild 1.jpg' THEN 'hevc' WHEN 'Bild 2.jpg' THEN 'mpeg4' ELSE 'h264' END, "
						   "CASE filename WHEN 'Bild 1.jpg' THEN 1280 WHEN 'Bild 2.jpg' THEN 720 ELSE 1920 END, CASE filename WHEN 'Bild 1.jpg' THEN 720 WHEN 'Bild 2.jpg' THEN 576 ELSE 800 END, "
						   "CASE filename WHEN 'Bild 1.jpg' THEN 'mp3 eng stereo, dts deu 5.1(side)' WHEN 'Bild 2.jpg' THEN 'ac3 eng 5.1(side), mp3 deu stereo' ELSE 'aac deu stereo' END FROM Entry WHERE filename <> 'Bild 4.jpg'"));
	}

	Tags::setAudioLanguage("de");
	MainWin win;
	show(win);
	QVERIFY(open(win, file));
	QVERIFY(findAll(win));
	QComboBox *sort	 = win.findChild<QComboBox *>("sort");
	const auto order = [&win] {
		QString result;
		for(int row = 0; row < win.entries()->rowCount(); row++) result += win.entries()->item(row).name.mid(5, 1);
		return result;
	};
	QCOMPARE(sort->count(), EntryModel::SortCodec + 1);
	sort->setCurrentIndex(EntryModel::SortResolution);
	QCOMPARE(order(), QString("4213"));
	sort->setCurrentIndex(EntryModel::SortCodec);
	QCOMPARE(order(), QString("4312"));
	sort->setCurrentIndex(EntryModel::SortAudio);
	QCOMPARE(order(), QString("4231"));
	// another language, another track
	const auto actions = win.findChild<QMenu *>("audioLanguage")->actions();
	for(QAction *action : actions) if(action->isCheckable() && (action->data().toString() == "en")) action->trigger();
	QCOMPARE(order(), QString("4132"));
	Tags::setAudioLanguage("de");
	sort->setCurrentIndex(EntryModel::SortName);
}

void TestUi::duplicateFilms()
{
	const QString file = mDir.filePath("duplicates.thumbarium");
	const auto	  add  = [&file](const QString &medium, const QString &folder, const QStringList &names) {
		DataBase db;
		db.setFile(file);
		if(!db.init() || !db.open()) return false;
		const DataBase::Id id	 = db.resolveFolderPath(medium, folder, FolderRecord::FR_HDD, true);
		QSqlQuery		   query = db.newQuery();
		for(const QString &name : names) {
			query.prepare("INSERT INTO Entry (filename, folder, generictype, filesize, mtime) VALUES (?, ?, 3, 1000, 1)");
			query.addBindValue(name);
			query.addBindValue(id);
			if(!query.exec()) return false;
		}
		return true;
	};
	{
		DataBase db;
		db.setFile(file);
		QVERIFY(db.init() && db.create() && TestFiles::selectTypes(db));
	}
	QVERIFY(add("Disk 1", "Movies", {"Alien AC3 720p.mkv", "Alien 3.mkv", "Heat (1995).mkv", "Zulu 720p.mkv"}));
	QVERIFY(add("Disk 2", "Movies", {"Alien 1080p.mkv", "Alien.avi", "Alien Open.Matte 720p.mkv", "Heat 720p.mkv", "Zulu UNCUT.mkv"}));
	QVERIFY(add("Disk 1", "Series/A", {"Pilot.mkv"}));
	QVERIFY(add("Disk 2", "Series/B", {"Pilot.mkv"}));
	QVERIFY(add("Disk 1", "Show A", {"101.mkv", "102.mkv", "103.mkv"}));
	QVERIFY(add("Disk 2", "Show B", {"101.mkv", "102.mkv", "103.mkv"}));

	const auto names = [](const MainWin &win) {
		QStringList result;
		for(int row = 0; row < win.entries()->rowCount(); row++) result << win.entries()->item(row).name.section('.', 0, 0) + (win.entries()->item(row).best ? "*" : "");
		return result.join("|");
	};
	const auto change = [&](MainWin &win, const QString &sql) {
		{
			DataBase db;
			db.setFile(file);
			if(!db.init() || !db.open() || !db.newQuery().exec(sql)) return false;
		}
		return open(win, file);
	};
	MainWin win;
	show(win);
	QVERIFY(open(win, file));
	QComboBox *type = win.findChild<QComboBox *>("type"), *sort = win.findChild<QComboBox *>("sort");
	QLineEdit *text = win.findChild<QLineEdit *>("search");
	sort->setCurrentIndex(EntryModel::SortName);

	// a version, however it is written
	text->setText("open matte");
	QTRY_COMPARE_WITH_TIMEOUT(names(win), QString("Alien Open"), 5000);
	text->clear();

	type->setCurrentIndex(EntryModel::DuplicateFilms);
	QTRY_COMPARE_WITH_TIMEOUT(names(win), QString("Alien 1080p*|Alien AC3 720p|Alien Open|Alien|Heat (1995)|Heat 720p*|Zulu 720p|Zulu UNCUT*"), 5000);
	QVERIFY(ready(win));
	QCOMPARE(win.entries()->duplicateSum().groups, 3);
	QCOMPARE(win.entries()->duplicateSum().spare, 5000);
	QVERIFY(win.entries()->item(0).shaded && !win.entries()->item(4).shaded && win.entries()->item(6).shaded);
	QCOMPARE(win.entries()->item(6).level, Duplicates::Possible);
	QCOMPARE(win.entries()->hits().size(), 2);
	shot(&win, "13-duplicates");

	// no duplicate, and taken back
	const auto pick = [&](const QList<int> &rows, const char *action) {
		win.findChild<QListView *>("files")->selectionModel()->clearSelection();
		for(int row : rows) win.findChild<QListView *>("files")->selectionModel()->select(win.entries()->index(row), QItemSelectionModel::Select);
		win.findChild<QAction *>(action)->trigger();
	};
	pick({0}, "apart");		// the best one
	QTRY_COMPARE_WITH_TIMEOUT(names(win), QString("Alien AC3 720p*|Alien Open|Alien|Heat (1995)|Heat 720p*|Zulu 720p|Zulu UNCUT*"), 5000);
	QVERIFY(ready(win));
	pick({5, 6}, "apart");		// the whole group
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 5, 5000);
	QVERIFY(ready(win));
	const auto choice = [&](bool all) {
		DuplicateChoice one = win.entries()->choice();
		one.apart = all;
		win.entries()->setChoice(one);
		win.findChild<QLineEdit *>("search")->setText(all ? "mkv" : "");
		return QTest::qWaitFor([&] { return !win.isLoading() && (win.entries()->rowCount() == 8); }, 5000);
	};
	QVERIFY(choice(true));
	QCOMPARE(win.entries()->surplus({}).size(), 0);		// nobody has read them
	QVERIFY(win.entries()->item(0).apart && win.entries()->item(1).apart && !win.entries()->item(4).apart);
	shot(&win, "16-apart");
	pick({0, 6}, "togetherAgain");
	QTRY_VERIFY_WITH_TIMEOUT(!win.isLoading() && !win.entries()->item(0).apart && !win.entries()->item(6).apart, 5000);
	QVERIFY(choice(false));

	// what may be another version is not selected by itself
	QListView *list = win.findChild<QListView *>("files");
	list->clearSelection();
	win.findChild<QAction *>("selectSurplus")->trigger();
	QCOMPARE(list->selectionModel()->selectedIndexes().size(), 0);
	QVERIFY(change(win, "INSERT OR REPLACE INTO Detail (entry, duration, width, height) SELECT id, 6000000, CASE WHEN filename LIKE '%1080p%' THEN 1920 ELSE 1280 END, 800 FROM Entry WHERE filename NOT LIKE '%UNCUT%'"));
	QVERIFY(ready(win));
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 8, 5000);
	win.findChild<QAction *>("selectSurplus")->trigger();
	QCOMPARE(list->selectionModel()->selectedIndexes().size(), 4);
	list->selectionModel()->select(win.entries()->index(5), QItemSelectionModel::ClearAndSelect);
	win.findChild<QAction *>("selectSurplus")->trigger();
	QCOMPARE(list->selectionModel()->selectedIndexes().size(), 1);
	QVERIFY(!win.entries()->item(list->selectionModel()->selectedIndexes().constFirst().row()).best);

	// none of these media has ever been connected
	QTRY_VERIFY_WITH_TIMEOUT(win.entries()->index(0).data(EntryModel::OfflineRole).toBool(), 5000);

	// other folders
	const auto choose = [&](const std::function<void(DuplicatesWin *)> &what) {
		QTimer::singleShot(200, qApp, [what] {
			DuplicatesWin *dialog = qobject_cast<DuplicatesWin *>(QApplication::activeModalWidget());
			if(dialog == nullptr) return;
			what(dialog);
			dialog->accept();
		});
		win.findChild<QAction *>("chooseDuplicates")->trigger();
		return ready(win);
	};
	QVERIFY(choose([this](DuplicatesWin *dialog) {
		QTreeWidget *folders = dialog->findChild<QTreeWidget *>("folders");
		QLabel		*count	 = dialog->findChild<QLabel *>("count");
		QTRY_COMPARE_WITH_TIMEOUT(count->text(), QString("15 film(s) are compared"), 5000);
		QTreeWidgetItem *disk = folders->topLevelItem(0)->child(0);
		folders->expandItem(disk);
		QCOMPARE(disk->checkState(0), Qt::PartiallyChecked);
		QCOMPARE(disk->child(1)->text(0), QString("Series"));
		QCOMPARE(disk->child(1)->checkState(0), Qt::Unchecked);
		shot(dialog, "14-duplicate-folders");
		disk->child(0)->setCheckState(0, Qt::Unchecked);		// Movies
		QCOMPARE(count->text(), QString("11 film(s) are compared"));
	}));
	QCOMPARE(names(win), QString("Alien 1080p*|Alien Open|Alien"));
	QVERIFY(open(win, file));		// it is remembered
	type->setCurrentIndex(EntryModel::DuplicateFilms);
	QVERIFY(ready(win));
	QTRY_COMPARE_WITH_TIMEOUT(names(win), QString("Alien 1080p*|Alien Open|Alien"), 5000);
	QVERIFY(choose([](DuplicatesWin *dialog) {
		// ticked in part because of its series: the first click takes everything away
		QTreeWidgetItem *disk = dialog->findChild<QTreeWidget *>("folders")->topLevelItem(0)->child(0);
		QCOMPARE(disk->checkState(0), Qt::PartiallyChecked);
		disk->setCheckState(0, Qt::Checked);
		QCOMPARE(disk->checkState(0), Qt::Unchecked);
		disk->setCheckState(0, Qt::Checked);
		QVERIFY(disk->checkState(0) != Qt::Unchecked);
		dialog->findChild<QPlainTextEdit *>("exceptions")->setPlainText("Movies");
	}));
	QCOMPARE(names(win), QString("Pilot*|Pilot"));
	QVERIFY(choose([](DuplicatesWin *dialog) { dialog->findChild<QPlainTextEdit *>("exceptions")->setPlainText("series"); }));
	QCOMPARE(win.entries()->rowCount(), 8);

	// all copies of what is searched
	text->setText("1995");
	QTRY_COMPARE_WITH_TIMEOUT(names(win), QString("Heat (1995)*|Heat 720p"), 5000);
	text->clear();
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 8, 5000);

	// three of four are gone, or one has become another film
	QVERIFY(change(win, "DELETE FROM Entry WHERE filename LIKE 'Alien%' AND filename <> 'Alien.avi' AND filename <> 'Alien 3.mkv'"));
	type->setCurrentIndex(EntryModel::DuplicateFilms);
	QTRY_COMPARE_WITH_TIMEOUT(names(win), QString("Heat (1995)*|Heat 720p|Zulu 720p|Zulu UNCUT*"), 5000);
	QVERIFY(change(win, "UPDATE Detail SET duration = 4000000 WHERE entry = (SELECT id FROM Entry WHERE filename = 'Heat 720p.mkv')"));		// as long as the other one it might be the same
	QVERIFY(change(win, "UPDATE Entry SET filename = 'Heat (1986) 720p.mkv' WHERE filename = 'Heat 720p.mkv'"));
	type->setCurrentIndex(EntryModel::DuplicateFilms);
	QTRY_COMPARE_WITH_TIMEOUT(names(win), QString("Zulu 720p|Zulu UNCUT*"), 5000);

	// a typing error, only if it is wanted
	QVERIFY(change(win, "UPDATE Entry SET filename = 'Das Schweigen der Laemmer.mkv' WHERE filename = 'Zulu 720p.mkv'"));
	QVERIFY(change(win, "UPDATE Entry SET filename = 'Das Schweigen der Lemmer.mkv' WHERE filename = 'Zulu UNCUT.mkv'"));
	type->setCurrentIndex(EntryModel::DuplicateFilms);
	QVERIFY(ready(win));
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 0, 5000);
	QVERIFY(choose([](DuplicatesWin *dialog) { dialog->findChild<QCheckBox *>("similar")->setChecked(true); }));
	QCOMPARE(win.entries()->rowCount(), 2);
}

// Folders with the same name in what is called "Series"
void TestUi::duplicateSeries()
{
	const QString file = mDir.filePath("series.thumbarium");
	const auto	  write = [this](const QString &disk, const QString &folder, const QStringList &names) {
		   for(const QString &name : names) if(!QDir(mDir.path()).mkpath(disk + '/' + folder) || !TestFiles::write(mDir.filePath(disk + '/' + folder + '/' + name), name.toUtf8())) return false;
		   return true;
	};
	QVERIFY(write("s1", "Series/Airwolf/S1", {"101.mkv", "102.mkv", "103.mkv"}) && write("s1", "Series/Alf/S1", {"101.mkv"}) && write("s1", "Movies", {"Airwolf.mkv"}));
	QVERIFY(write("s2", "x/Series to check/Airwolf 1080p x265", {"Airwolf S01E01.mkv", "Airwolf S01E02.mkv"}) && write("s2", "x/Series to check/Duck Tales", {"S01E01.mkv"}) && write("s2", "x/Series to check/Duck Tales (2017)", {"S01E01.mkv"}));
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	for(const char *disk : {"s1", "s2"}) {
		bool done = false;
		QVERIFY(win.startJob(new ScanJob(file, mDir.filePath(disk), disk, FolderRecord::FR_HDD), [&done] { done = true; }));
		QTRY_VERIFY_WITH_TIMEOUT(done, 30000);
		QVERIFY(ready(win));
	}
	QComboBox *type = win.findChild<QComboBox *>("type");
	win.findChild<QComboBox *>("sort")->setCurrentIndex(EntryModel::SortName);
	win.findChild<QAction *>("duplicateSeries")->trigger();
	QCOMPARE(type->currentIndex(), static_cast<int>(EntryModel::DuplicateSeries));
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 4, 5000);
	QVERIFY(ready(win));
	const auto item = [&win](int row) { return win.entries()->item(row); };
	QCOMPARE(item(0).name, QString("Airwolf"));
	QVERIFY(item(0).best && item(0).missing.isEmpty() && (item(0).files == 3));
	QCOMPARE(item(1).missing.size(), 1);
	QVERIFY(win.entries()->index(1).data(Qt::ToolTipRole).toString().contains("S01E03"));
	QCOMPARE(item(2).name, QString("Duck Tales"));
	QVERIFY((item(2).level == Duplicates::Possible) || (item(3).level == Duplicates::Possible));
	shot(&win, "17-series");

	// only some disks or folders, below one that is not wanted
	const auto choose = [&win](const std::function<void(QTreeWidgetItem *)> &what) {
		bool found = false;
		QTimer::singleShot(200, qApp, [what, &found] {
			DuplicatesWin *dialog = qobject_cast<DuplicatesWin *>(QApplication::activeModalWidget());
			if(dialog == nullptr) return;
			found = true;
			what(dialog->findChild<QTreeWidget *>("folders")->topLevelItem(0));
			dialog->accept();
		});
		win.findChild<QAction *>("chooseDuplicates")->trigger();
		return found && ready(win);
	};
	QVERIFY(choose([](QTreeWidgetItem *all) { all->setCheckState(0, Qt::Unchecked); }));
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 0, 5000);
	QVERIFY(choose([](QTreeWidgetItem *all) { all->child(1)->setCheckState(0, Qt::Checked); }));
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 2, 5000);
	QCOMPARE(item(0).name, QString("Duck Tales"));
	QVERIFY(choose([](QTreeWidgetItem *all) {
		all->child(0)->setCheckState(0, Qt::Checked);
		all->child(1)->setCheckState(0, Qt::Unchecked);
		all->treeWidget()->expandItem(all->child(1));
		all->child(1)->child(0)->setCheckState(0, Qt::Checked);		// x
	}));
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 4, 5000);
	QCOMPARE(item(0).name, QString("Airwolf"));

	// nothing can be deleted here, not even in edit mode
	win.findChild<QListView *>("files")->selectAll();
	QVERIFY(!win.findChild<QAction *>("deleteOriginals")->isEnabled() && !win.findChild<QAction *>("selectSurplus")->isVisible() && !win.findChild<QAction *>("apart")->isVisible());

	win.findChild<QComboBox *>("sort")->setCurrentIndex(EntryModel::SortSize);
	QCOMPARE(win.entries()->rowCount(), 4);
	win.findChild<QComboBox *>("sort")->setCurrentIndex(EntryModel::SortName);
	win.findChild<QLineEdit *>("search")->setText("x265");
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 2, 5000);
	QVERIFY(ready(win));

	// a double click shows what is in it
	win.findChild<QListView *>("files")->setCurrentIndex(win.entries()->index(1));
	QVERIFY(QMetaObject::invokeMethod(&win, "activate"));
	QVERIFY(ready(win));
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 2, 5000);
	QCOMPARE(item(0).name, QString("Airwolf S01E01.mkv"));
	QVERIFY(type->currentIndex() == 0 && win.findChild<QLineEdit *>("search")->text().isEmpty());
}

void TestUi::filmNaming()
{
	const QString file = mDir.filePath("naming.thumbarium");
	QVERIFY(QDir(mDir.path()).mkpath("named/2"));
	for(const char *name : {"named/Ironheart EM.mkv", "named/2/Ironheart 720p.mkv"}) QVERIFY(TestFiles::write(mDir.filePath(name), name));
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	bool done = false;
	QVERIFY(win.startJob(new ScanJob(file, mDir.filePath("named"), "Disk", FolderRecord::FR_HDD), [&done] { done = true; }));
	QTRY_VERIFY_WITH_TIMEOUT(done, 30000);
	QVERIFY(ready(win));
	win.findChild<QComboBox *>("type")->setCurrentIndex(EntryModel::DuplicateFilms);
	QVERIFY(ready(win));
	QCOMPARE(win.entries()->rowCount(), 0);

	const auto name = [&win](const std::function<void(NamingWin *)> &what) {
		QTimer::singleShot(300, qApp, [what] {
			NamingWin *dialog = qobject_cast<NamingWin *>(QApplication::activeModalWidget());
			if(dialog == nullptr) return;
			what(dialog);
			dialog->accept();
		});
		win.findChild<QAction *>("naming")->trigger();
	};
	name([this](NamingWin *dialog) {
		QTableWidget *table = dialog->findChild<QTableWidget *>("preview");
		QTRY_COMPARE_WITH_TIMEOUT(table->rowCount(), 2, 5000);
		QCOMPARE(table->item(1, 1)->text(), QString("Ironheart EM"));
		dialog->findChild<QPlainTextEdit *>("patterns")->setPlainText("{year}");
		QTRY_VERIFY(!dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled());
		dialog->findChild<QPlainTextEdit *>("patterns")->setPlainText("{title} ({year}) {rest}");
		dialog->findChild<QPlainTextEdit *>("words")->setPlainText("EM");
		QTRY_COMPARE(table->item(1, 1)->text(), QString("Ironheart"));
		shot(dialog, "20-naming");
	});
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 2, 5000);
	QVERIFY(open(win, file));		// it is remembered
	win.findChild<QComboBox *>("type")->setCurrentIndex(EntryModel::DuplicateFilms);
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 2, 5000);
	QVERIFY(ready(win));
	name([](NamingWin *dialog) {
		QCOMPARE(dialog->findChild<QPlainTextEdit *>("words")->toPlainText(), QString("EM"));
		dialog->findChild<QPlainTextEdit *>("words")->clear();
	});
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 0, 5000);
}

void TestUi::duplicateAlbumsAndPhotos()
{
	const QString file = mDir.filePath("albums.thumbarium");
	const auto	  write = [this](const QString &path, const QByteArray &content) { return QDir(mDir.path()).mkpath(QFileInfo("m/" + path).path()) && TestFiles::write(mDir.filePath("m/" + path), content); };
	const QByteArray photo = TestFiles::encoded(TestFiles::picture(300, 200), "JPG"), other = TestFiles::encoded(TestFiles::picture(310, 200), "JPG");
	QVERIFY(write("Musik/Queen - Innuendo/01 - Innuendo.mp3", "1") && write("Musik/Queen - Innuendo/02 - Headlong.mp3", "2") && write("Musik/Queen - Innuendo/03 - Bijou.mp3", "3"));
	QVERIFY(write("alt/Queen - Innuendo (1991)/CD1/01 Innuendo.mp3", "1") && write("alt/Queen - Innuendo (1991)/CD2/01 Headlong.mp3", "2"));
	QVERIFY(write("Musik/Abba - Waterloo/01 - Waterloo.mp3", "4"));
	QVERIFY(write("Fotos/a.jpg", photo) && write("Fotos/2/b.jpg", photo) && write("Fotos/c.jpg", other) && write("Fotos/d.jpg", photo));
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	bool done = false;
	QVERIFY(win.startJob(new ScanJob(file, mDir.filePath("m"), "Disk", FolderRecord::FR_HDD), [&done] { done = true; }));
	QTRY_VERIFY_WITH_TIMEOUT(done, 30000);
	QVERIFY(ready(win));
	win.findChild<QComboBox *>("sort")->setCurrentIndex(EntryModel::SortName);
	const auto item = [&win](int row) { return win.entries()->item(row); };

	win.findChild<QAction *>("duplicateAlbums")->trigger();
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 2, 5000);
	QVERIFY(ready(win));
	QVERIFY(item(0).best && item(0).isFolder && (item(0).name == "Queen - Innuendo") && (item(0).files == 3) && item(0).missing.isEmpty());
	QCOMPARE(item(1).files, 2);
	QCOMPARE(item(1).missing, QStringList({"03 - Bijou"}));
	shot(&win, "18-albums");

	win.findChild<QAction *>("duplicatePhotos")->trigger();
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 3, 5000);
	QVERIFY(ready(win));
	QVERIFY(!item(0).isFolder && (item(0).level == Duplicates::Same) && (item(0).group == item(2).group));
	win.findChild<QAction *>("selectSurplus")->trigger();
	QCOMPARE(win.findChild<QListView *>("files")->selectionModel()->selectedIndexes().size(), 2);
	shot(&win, "19-photos");
	win.findChild<QLineEdit *>("search")->setText("c.jpg");
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 0, 5000);
	win.findChild<QLineEdit *>("search")->setText("b.jpg");
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 3, 5000);

	// SQLite looks only at the photos, and only at the folders with music
	DataBase db;
	db.setFile(file);
	QVERIFY(db.init() && db.open());
	for(const auto &[sql, index] : {std::pair<const char *, const char *>("SELECT filesize, fingerprint FROM Entry WHERE generictype IN (1, 2) AND length(fingerprint) > 0 GROUP BY filesize, fingerprint HAVING count(*) > 1", "PhotoContent"),
									{"SELECT e.folder, count(*) FROM Entry e LEFT JOIN Detail d ON d.entry = e.id WHERE e.generictype = 4 GROUP BY e.folder", "MusicFolder"}}) {
		QSqlQuery query = db.newQuery();
		QString	  plan;
		QVERIFY(query.exec(QString("EXPLAIN QUERY PLAN ") + sql));
		while(query.next()) plan += query.value(3).toString() + "\n";
		QVERIFY2(plan.contains(index), qPrintable(plan));
	}
}

// With real files: who has no partner any more disappears
void TestUi::deleteDuplicates()
{
	const QString file = mDir.filePath("copies.thumbarium");
	QDir		  source(mDir.filePath("copies"));
	QVERIFY(source.mkpath("A") && source.mkpath("B"));
	if(MediumRecord::fromPath(source.path()).serials[MediumRecord::thisSystem()].isEmpty()) QSKIP("this volume has no number");
	for(const char *name : {"A/Alien.mkv", "B/Alien 720p.mkv", "B/Alien AC3.mkv", "A/Heat.mkv", "B/Heat 720p.mkv"}) QVERIFY(TestFiles::write(source.filePath(name), name));
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	bool done = false;
	QVERIFY(win.startJob(new ScanJob(file, source.path(), "Disk", FolderRecord::FR_HDD), [&done] { done = true; }));
	QTRY_VERIFY_WITH_TIMEOUT(done, 30000);
	QVERIFY(ready(win));
	{
		DataBase db;		// as if they were films, one that cannot be read is no copy
		db.setFile(file);
		QVERIFY(db.init() && db.open() && db.newQuery().exec("UPDATE Entry SET status = 0") && db.newQuery().exec("INSERT OR REPLACE INTO Detail (entry, duration) SELECT id, 6000000 FROM Entry"));
	}
	win.findChild<QComboBox *>("sort")->setCurrentIndex(EntryModel::SortName);
	win.findChild<QComboBox *>("type")->setCurrentIndex(EntryModel::DuplicateFilms);
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 5, 5000);
	QVERIFY(ready(win));
	QTest::qWait(300);
	QVERIFY(!win.entries()->index(0).data(EntryModel::OfflineRole).toBool());

	// all copies: a warning, and nothing happens without an answer
	QListView *list = win.findChild<QListView *>("files");
	QAction	  *mode = win.findChild<QAction *>("editMode");
	QTimer::singleShot(150, qApp, [] {
		QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
		for(QAbstractButton *one : box->buttons()) if(box->buttonRole(one) != QMessageBox::RejectRole) { one->click(); return; }
	});
	mode->setChecked(true);
	list->selectAll();
	QString text;
	const std::function<void()> ask = [&] {		// the disk is asked first
		QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
		if(box == nullptr) {
			QTimer::singleShot(50, qApp, ask);
			return;
		}
		text = box->informativeText();
		if(text.contains("Attention")) shot(box, "15-delete-all");
		box->reject();
	};
	QTimer::singleShot(150, qApp, ask);
	win.findChild<QAction *>("deleteOriginals")->trigger();
	QVERIFY2(text.startsWith("Attention: no other copy that is certain and undamaged would be left of 5 file(s)"), qPrintable(text));
	list->clearSelection();
	list->selectionModel()->select(win.entries()->index(0), QItemSelectionModel::Select);
	QTimer::singleShot(150, qApp, ask);
	win.findChild<QAction *>("deleteOriginals")->trigger();
	QVERIFY2(!text.isEmpty() && !text.contains("Attention") && !text.contains("not connected"), qPrintable(text));

	// for good and not to the recycle bin of whoever runs this
	const auto remove = [&](const QList<int> &rows) {
		QList<OriginalJob::File> files;
		for(int row : rows) files << OriginalJob::File{win.entries()->item(row).ref(), win.entries()->item(row).size, win.entries()->item(row).modified};
		bool over = false;
		return win.startJob(new OriginalJob(file, OriginalJob::Delete, files, QString()), [&over] { over = true; }) && QTest::qWaitFor([&over] { return over; }, 20000);
	};
	QVERIFY(remove({0, 1}));
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 2, 10000);
	QVERIFY(win.entries()->item(0).name.startsWith("Heat"));
	QCOMPARE(source.entryList({"*"}, QDir::Files).size() + QDir(source.filePath("A")).entryList(QDir::Files).size() + QDir(source.filePath("B")).entryList(QDir::Files).size(), 3);
	QVERIFY(ready(win));
	QVERIFY(remove({0}));
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 0, 10000);
	QVERIFY(QDir(source.filePath("A")).exists("Heat.mkv") || QDir(source.filePath("B")).exists("Heat 720p.mkv"));
}

void TestUi::settingsChoices()
{
	DataBase db;
	QVERIFY(db.init());
	db.setFile(mDir.filePath("settings.thumbarium"));
	QVERIFY(db.create());
	const QString films = CatalogSettings::key(FileType::GT_VIDEO);

	// a value that is not in the list survives
	CatalogSettings::Values values;
	values.quality		  = 77;
	values.framesPerVideo = 13;
	db.getSettings()->setValues(films, values);

	SettingsWin window(&db);
	QTreeWidget *types	= window.findChild<QTreeWidget *>("types");
	QComboBox	*frames = window.findChild<QComboBox *>("frames");
	const auto	 choose = [types](const QString &group, const QString &suffix) {
		QTreeWidgetItem *item = types->findItems(group, Qt::MatchExactly).value(0);
		for(int i = 0; !suffix.isEmpty() && (i < item->childCount()); i++) {
			if(item->child(i)->text(0) != suffix) continue;
			types->setCurrentItem(item->child(i));
			return;
		}
		types->setCurrentItem(item);
	};
	choose(FileType::name(FileType::GT_IMAGE), QString());
	QVERIFY(frames->isHidden());
	QVERIFY(!window.findChild<QComboBox *>("previewSize")->isHidden());
	choose(FileType::name(FileType::GT_VIDEO), QString());
	QVERIFY(!frames->isHidden());
	QCOMPARE(frames->currentData().toInt(), 13);
	choose(FileType::name(FileType::GT_VIDEO), "mkv");
	QVERIFY(!frames->currentData().isValid());		// inherited
	QVERIFY(frames->currentText().contains("13"));
	frames->setCurrentIndex(frames->findData(25));
	QCOMPARE(window.findChild<QComboBox *>("marks")->currentData().toInt(), static_cast<int>(CatalogSettings::AllMarks));
	window.findChild<QComboBox *>("marks")->setCurrentIndex(1);
	QCOMPARE(window.findChild<QLineEdit *>("markName")->text(), QString(".thumbarium-id"));
	window.findChild<QTabWidget *>()->setCurrentIndex(2);
	shot(&window, "14-marks");
	window.findChild<QLineEdit *>("markName")->setText(".meine-id");
	window.accept();
	QVERIFY(!window.isOutdated() && (window.shrink() == SettingsWin::Nothing));		// the catalog is empty
	QVERIFY(!window.findChild<QPushButton *>("shrinkAll")->isEnabled());

	CatalogSettings saved;
	QVERIFY(saved.load(&db));
	QCOMPARE(saved.marks(), CatalogSettings::NeededMarks);
	QCOMPARE(saved.markName(), QString(".meine-id"));
	saved.setMarkName(" ");
	QCOMPARE(saved.markName(), QString(".thumbarium-id"));
	QCOMPARE(saved.media(FileType::GT_VIDEO).quality, 77);
	QCOMPARE(saved.media("a.avi", FileType::GT_VIDEO).framesPerVideo, 13);
	QCOMPARE(saved.media("a.mkv", FileType::GT_VIDEO).framesPerVideo, 25);
	QCOMPARE(saved.media(FileType::GT_VIDEO).thumbSize, 256);
	QCOMPARE(saved.media(FileType::GT_DOCUMENT).previewSize, 1280);
	QCOMPARE(saved.values(films).fields.has_value(), true);
	QVERIFY(!saved.values("mkv").fields);
}

void TestUi::detailsDialog()
{
	QList<EntryMeta::Edit> written;
	QString				   error;
	int					   calls = 0;
	const auto save = [&](const QList<EntryMeta::Edit> &edits, const MetaWin::DoneFunction &done) {
		written = edits;
		calls++;
		done(error);
	};
	const auto value = [](MetaWin &win, int row) { return qobject_cast<QLineEdit *>(win.findChild<QTableWidget *>("details")->cellWidget(row, 1)); };
	const auto name	 = [](MetaWin &win, int row) { return qobject_cast<QComboBox *>(win.findChild<QTableWidget *>("details")->cellWidget(row, 0)); };

	MetaWin win({"Cast", "Year"}, "a.mkv", 1, save);
	win.accept();
	QCOMPARE(calls, 0);		// it does not know yet what is in the catalog
	win.setFields({{"Mood", {"good"}, false}});
	QCOMPARE(win.findChild<QTableWidget *>("details")->rowCount(), 3);
	QVERIFY(win.edits().isEmpty());
	value(win, 1)->setText(" One ");
	win.findChild<QPushButton *>("addField")->click();
	name(win, 3)->setEditText("Cast");
	value(win, 3)->setText("Two");
	value(win, 0)->clear();

	// it stays open with everything in it when the catalog cannot be written
	win.show();
	error = "no";
	answer(200, QMessageBox::Ok);
	win.accept();
	QVERIFY(win.isVisible());
	QCOMPARE(value(win, 3)->text(), QString("Two"));
	error.clear();
	win.accept();
	QVERIFY(!win.isVisible());
	QCOMPARE(calls, 2);
	QCOMPARE(written.size(), 2);
	QCOMPARE(written.at(0).name, QString("Mood"));
	QVERIFY(written.at(0).values.isEmpty());
	QCOMPARE(written.at(1).values, QStringList({"One", "Two"}));

	// several files: only what was changed
	MetaWin many({"Cast"}, "a.mkv", 5, save);
	many.setFields({{"Cast", {}, true}, {"Year", {"1984"}, false}, {"Mood", {}, true}});
	QVERIFY(many.edits().isEmpty());
	value(many, 1)->setText("1985");
	value(many, 2)->setText("bad");
	QCOMPARE(many.edits().size(), 2);
	QVERIFY(!many.edits().at(1).add);
	shot(&many, "9-details");
	// what the file says is shown, and can be replaced
	MetaWin photo({"Lens"}, "a.jpg", 1, save);
	photo.setFields({{"#camera", {"Mine"}, false}}, {{"camera", {"Theirs"}, false}, {"lens", {"Nikkor"}, false}});
	QCOMPARE(photo.findChild<QTableWidget *>("details")->rowCount(), EntryDetail::fieldTitle("lens") == "Lens" ? 2 : 3);
	QVERIFY(photo.edits().isEmpty());
	QCOMPARE(name(photo, 0)->currentText(), EntryDetail::fieldTitle("camera"));
	QVERIFY(value(photo, 1)->placeholderText().contains("Nikkor"));
	value(photo, 1)->setText("Another");
	value(photo, 0)->clear();
	QCOMPARE(photo.edits().size(), 2);
	QCOMPARE(photo.edits().at(0).name, QString("#camera"));
	QVERIFY(photo.edits().at(0).values.isEmpty());
	QCOMPARE(photo.edits().at(1).name, QString("#lens"));

	MetaWin added({}, "a.mkv", 5, save);
	added.setFields({{"Cast", {}, true}});
	added.findChild<QPushButton *>("addField")->click();
	name(added, 1)->setEditText("Cast");
	value(added, 1)->setText("Three");
	QCOMPARE(added.edits().size(), 1);
	QVERIFY(added.edits().at(0).add);		// besides the different ones
}

void TestUi::detailsInWindow()
{
	QVERIFY(fill("own.thumbarium", 300));
	const QString file = mDir.filePath("own.thumbarium");
	MainWin win;
	show(win);
	QVERIFY(open(win, file));
	QVERIFY(findAll(win));
	QListView *list = win.findChild<QListView *>("files");
	list->setCurrentIndex(win.entries()->index(10));
	list->selectionModel()->select(QItemSelection(win.entries()->index(10), win.entries()->index(19)), QItemSelectionModel::ClearAndSelect);

	QTimer fill;
	connect(&fill, &QTimer::timeout, &win, [] {
		MetaWin *dialog = qobject_cast<MetaWin *>(QApplication::activeModalWidget());
		if(dialog == nullptr) return;
		QTableWidget *table = dialog->findChild<QTableWidget *>("details");
		if(!table->isEnabled() || (table->rowCount() == 0)) return;
		qobject_cast<QComboBox *>(table->cellWidget(0, 0))->setEditText("Place");
		qobject_cast<QLineEdit *>(table->cellWidget(0, 1))->setText("Musterstadt");
		dialog->accept();
	});
	fill.start(30);
	QVERIFY(QMetaObject::invokeMethod(&win, "editDetails"));
	fill.stop();
	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.open());
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("SELECT count(*) FROM Meta WHERE name = 'Place'") && query.next());
	QCOMPARE(query.value(0).toInt(), 10);
	query.finish();

	// all of them are still chosen after the list was read again
	win.entries()->setSorting(EntryModel::SortSize, Qt::DescendingOrder);
	QVERIFY(ready(win));
	QCOMPARE(list->selectionModel()->selectedIndexes().size(), 10);

	// found by what was entered
	win.findChild<QLineEdit *>("search")->setText("musterst");
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->fileCount(), 10, 20000);
	list->setCurrentIndex(win.entries()->index(0));
	const QList<QLabel *> labels = win.findChild<DetailPanel *>()->findChildren<QLabel *>();
	QTRY_VERIFY(std::any_of(labels.cbegin(), labels.cend(), [](const QLabel *label) { return label->text().contains("Musterstadt"); }));

	// closing waits for what is not written yet
	QVERIFY(db.beginTransaction());
	bool written = false;
	win.write([](DataBase &other) {
		QSqlQuery change = other.newQuery();
		return change.exec("UPDATE Meta SET value = 'Neustadt'");
	}, [&written](bool ok) { written = ok; });
	QTimer::singleShot(700, &win, [&db] { db.rollback(); });
	win.close();
	QVERIFY(written);
	QVERIFY(!win.isVisible());
}

void TestUi::framesDialog()
{
	const QString path = mDir.filePath("Film.avi");
	QVERIFY(TestFiles::write(path, TestFiles::avi(320, 240, 500, 24)));
	QList<MediaPreview> frames;
	for(int i = 0; i < 6; i++) {
		frames << MediaReader::makePreview(TestFiles::picture(320, 240, i), MediaPreview::Frame, 320, 85);
		frames.last().timeMs = 1000 * i;
	}
	QList<qint64>		keep;
	QList<MediaPreview> added;
	QString				error = "no", where;
	int					calls = 0;
	FramesWin win("Film.avi", MediaSettings(), [&where] { return where; }, [&](const QList<qint64> &before, const QList<qint64> &stay, const QList<MediaPreview> &more, const FramesWin::DoneFunction &done) {
		QCOMPARE(before.size(), 6);
		keep  = stay;
		added = more;
		calls++;
		done(error);
	});
	win.setAttribute(Qt::WA_DontShowOnScreen);
	win.show();
	QListWidget *old = win.findChild<QListWidget *>("oldFrames"), *fresh = win.findChild<QListWidget *>("newFrames");
	QPushButton *ok	 = win.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
	QVERIFY(!ok->isEnabled());
	win.setFrames(frames);
	QCOMPARE(old->count(), 6);
	QVERIFY(ok->isEnabled());
	for(int i = 0; i < 6; i++) old->item(i)->setCheckState(Qt::Unchecked);
	QVERIFY(!ok->isEnabled());		// one has to stay
	old->item(2)->setCheckState(Qt::Checked);

	win.readMore();
	QVERIFY(!win.isReading());		// the medium is not there
	where = path;
	win.readMore();
	QVERIFY(win.isReading());
	QTRY_VERIFY_WITH_TIMEOUT(!win.isReading(), 20000);
	const int found = fresh->count();
	QVERIFY(found >= 5);
	win.readMore();
	QTRY_VERIFY_WITH_TIMEOUT(!win.isReading(), 20000);
	QVERIFY(fresh->count() > found);
	fresh->item(1)->setCheckState(Qt::Checked);
	shot(&win, "10-frames");

	answer(200, QMessageBox::Ok);
	win.accept();
	QVERIFY(win.isVisible());		// not written, nothing is lost
	QCOMPARE(fresh->item(1)->checkState(), Qt::Checked);
	error.clear();
	win.accept();
	QVERIFY(!win.isVisible());
	QCOMPARE(calls, 2);
	QCOMPARE(keep, QList<qint64>({2000}));
	QCOMPARE(added.size(), 1);

	// closed in the middle of reading
	{
		FramesWin other("Film.avi", MediaSettings(), [&where] { return where; }, nullptr);
		other.setFrames(frames);
		other.readMore();
	}
	QTest::qWait(300);
}

void TestUi::framesInStrip()
{
	AppSettings().setValue("askRemovePictures", false);		// see removePictures()
	const QString file = mDir.filePath("strip.thumbarium");
	QDir		  source(mDir.filePath("strip"));
	QVERIFY(source.mkpath("."));
	QVERIFY(TestFiles::write(source.filePath("a.avi"), TestFiles::avi(320, 240, 500, 24)));
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	bool done = false;
	QVERIFY(win.startJob(new ScanJob(file, source.path(), "CD", FolderRecord::FR_HDD), [&done] { done = true; }));
	QTRY_VERIFY_WITH_TIMEOUT(done, 30000);
	QVERIFY(ready(win));
	QVERIFY(findAll(win));
	win.findChild<QListView *>("files")->setCurrentIndex(win.entries()->index(0));
	PreviewView *view  = win.findChild<DetailPanel *>()->preview();
	QListWidget *strip = view->findChild<QListWidget *>();
	QTRY_VERIFY(strip->count() >= 8);
	const int before = strip->count();
	strip->clearSelection();
	strip->setCurrentRow(1);
	strip->item(3)->setSelected(true);
	QVERIFY(view->removeAction()->isEnabled());
	view->removeAction()->trigger();
	QTRY_COMPARE(strip->count(), before - 2);
	strip->selectAll();
	QVERIFY(!view->removeAction()->isEnabled());		// never all of them
}

void TestUi::editMode()
{
	const QString file = mDir.filePath("edit.thumbarium");
	QDir		  source(mDir.filePath("edit"));
	QVERIFY(source.mkpath("."));
	if(MediumRecord::fromPath(source.path()).serials[MediumRecord::thisSystem()].isEmpty()) QSKIP("this volume has no number");
	for(const char *name : {"a.jpg", "b.jpg", "c.jpg"}) QVERIFY(TestFiles::write(source.filePath(name), TestFiles::encoded(TestFiles::picture(300, 200), "JPG")));
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	bool done = false;
	QVERIFY(win.startJob(new ScanJob(file, source.path(), "CD", FolderRecord::FR_HDD), [&done] { done = true; }));
	QTRY_VERIFY_WITH_TIMEOUT(done, 30000);
	QVERIFY(ready(win));
	QVERIFY(findAll(win));
	QListView *list = win.findChild<QListView *>("files");
	list->setCurrentIndex(win.entries()->index(0));

	QAction *mode = win.findChild<QAction *>("editMode"), *rename = win.findChild<QAction *>("renameOriginal"), *remove = win.findChild<QAction *>("deleteOriginals");
	QLabel	*hint = win.findChild<QLabel *>("editHint");
	QVERIFY(!mode->isChecked() && !rename->isVisible() && !rename->isEnabled() && !remove->isEnabled() && hint->isHidden());
	QVERIFY(QMetaObject::invokeMethod(&win, "deleteOriginals"));		// not even so
	const auto press = [](const QString &button) {
		QTimer::singleShot(150, qApp, [button] {
			QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
			if(box == nullptr) return;
			for(QAbstractButton *one : box->buttons()) {
				if((box->buttonRole(one) == QMessageBox::RejectRole) == (button == "no")) {
					one->click();
					return;
				}
			}
		});
	};
	press("no");
	mode->setChecked(true);
	QVERIFY(!mode->isChecked() && hint->isHidden());
	press("yes");
	mode->setChecked(true);
	QVERIFY(mode->isChecked() && !hint->isHidden() && rename->isEnabled() && remove->isEnabled());
	shot(&win, "11-edit");

	QTimer::singleShot(150, qApp, [this] {
		QInputDialog *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
		if(dialog == nullptr) return;
		shot(dialog, "12-rename");
		dialog->setTextValue("z.jpg");
		dialog->accept();
	});
	rename->trigger();
	QTRY_VERIFY_WITH_TIMEOUT(source.exists("z.jpg"), 20000);
	QVERIFY(ready(win));
	QTRY_COMPARE(win.entries()->item(2).name, QString("z.jpg"));

	list->selectAll();
	QVERIFY(!rename->isEnabled() && remove->isEnabled());
	press("no");
	remove->trigger();
	QTest::qWait(100);
	QCOMPARE(source.entryList(QDir::Files).size(), 3);

	mode->setChecked(false);
	QVERIFY(!remove->isEnabled() && !remove->isVisible() && hint->isHidden());
}

static QByteArray contentOf(const QString &path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

static Job::Result runNow(Job &job)
{
	job.start();
	job.wait();
	return job.result();
}

void TestUi::exportPages()
{
	const QString file = mDir.filePath("export.thumbarium");
	QDir		  source(mDir.filePath("export"));
	const QString shots = qEnvironmentVariable("THUMBARIUM_SHOTS");		// to look at them in a browser
	const QString target = shots.isEmpty() ? mDir.path() : shots;
	QVERIFY(source.mkpath("Urlaub & Meer/Strand"));
	QVERIFY(source.mkpath("Musik"));
	QVERIFY(source.mkpath("leer"));
	for(int i = 0; i < 12; i++) QVERIFY(TestFiles::write(source.filePath(QString("Urlaub & Meer/Bild %1.jpg").arg(i)), TestFiles::encoded(TestFiles::picture(900, 600, i), "JPG")));
	QVERIFY(TestFiles::write(source.filePath("Urlaub & Meer/Strand/Film.avi"), TestFiles::avi(640, 360, 200, 5)));
	for(const char *name : {"1.flac", "2.flac"}) QVERIFY(TestFiles::write(source.filePath(QString("Musik/") + name), TestFiles::flac({"TITLE=<b>Lied</b>", "ARTIST=Wer"}, TestFiles::encoded(TestFiles::picture(400, 400, 3), "JPG"))));
	QVERIFY(TestFiles::write(source.filePath("&lt;x&gt; '#%20 liesmich.txt"), "x"));

	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.create());
	QVERIFY(TestFiles::selectTypes(db));
	ScanJob scan(file, source.path(), "Platte </script><script>alert(1)</script>", FolderRecord::FR_HDD);
	QCOMPARE(runNow(scan), Job::Succeeded);

	HtmlExport::Options options;
	options.folder	= target;
	options.title	= "Mein: Katalog";
	options.perPage = 5;
	HtmlExport job(file, options);
	QCOMPARE(runNow(job), Job::Succeeded);
	QCOMPARE(job.files(), 16);
	const QDir root = QFileInfo(job.startPage()).dir();
	QVERIFY(root.dirName().startsWith("Mein_ Katalog"));

	// Every link leads somewhere, nothing comes from outside, no name is taken for HTML
	static const QRegularExpression link("(?:href|src)=\"([^\"]*)\"");
	int			 pages = 0;
	QDirIterator it(root.path(), {"*.html"}, QDir::Files, QDirIterator::Subdirectories);
	while(it.hasNext()) {
		const QFileInfo page(it.next());
		const QString	text = QString::fromUtf8(contentOf(page.filePath()));
		pages++;
		QVERIFY(!text.contains("alert(1)</script>") && !text.contains("<b>Lied") && !text.contains("http"));
		auto links = link.globalMatch(text);
		while(links.hasNext()) {
			const QString to = links.next().captured(1);
			QVERIFY2(page.dir().exists(to), qPrintable(page.fileName() + " -> " + to));
		}
	}
	QCOMPARE(pages, 1 + 4 + 2 + 4 + 3 + 16 - 1);		// start, folders and kinds with their further pages, files
	const QByteArray data = contentOf(root.filePath("data/files1.js"));
	QVERIFY(data.contains("Bild 11.jpg") && data.contains("Wer") && !data.contains('<') && !contentOf(root.filePath("data/folders.js")).contains('<'));
	QCOMPARE(root.entryList({"folder*.html"}).filter("-3").size(), 1);
	QVERIFY(!QDir(root.filePath("pictures/0")).entryList({"*-large.jpg"}).isEmpty() && !QDir(root.filePath("pictures/0")).entryList({"*-3.jpg"}).isEmpty());

	// a second time beside the first, a part, without pages for files
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("SELECT id FROM Folder WHERE name = 'Strand'") && query.next());
	options.below = query.value(0).toLongLong();
	options.pages = false;
	HtmlExport part(file, options);
	QCOMPARE(runNow(part), Job::Succeeded);
	QCOMPARE(part.files(), 1);
	QVERIFY(part.startPage() != job.startPage());
	QVERIFY(!QFileInfo(part.startPage()).dir().exists("files"));
	options.below = FolderRecord::TopLevel;
	QVERIFY(query.exec("SELECT id FROM Entry WHERE filename LIKE 'Bild 1%'"));
	while(query.next()) options.files << query.value(0).toLongLong();
	HtmlExport some(file, options);
	QCOMPARE(runNow(some), Job::Succeeded);
	QCOMPARE(some.files(), 3);

	// nothing half is left
	const QStringList before = QDir(target).entryList(QDir::Dirs);
	options.files = {99999};
	HtmlExport none(file, options);
	QCOMPARE(runNow(none), Job::Failed);
	options.files.clear();
	HtmlExport stopped(file, options);
	connect(&stopped, &Job::progress, &stopped, [&stopped](const JobProgress &state) { if(state.total > 0) stopped.cancel(); }, Qt::DirectConnection);
	QCOMPARE(runNow(stopped), Job::Cancelled);
	QCOMPARE(QDir(target).entryList(QDir::Dirs), before);
	HtmlExport late(file, options);		// when nearly everything is written
	connect(&late, &Job::progress, &late, [&late](const JobProgress &state) { if((state.total > 0) && (state.count == state.total)) late.cancel(); }, Qt::DirectConnection);
	QCOMPARE(runNow(late), Job::Cancelled);
	QCOMPARE(QDir(target).entryList(QDir::Dirs), before);
	options.folder = mDir.filePath("nowhere");
	HtmlExport nowhere(file, options);
	QCOMPARE(runNow(nowhere), Job::Failed);
}

void TestUi::mapLinks()
{
	QCOMPARE(MapLink::url(MapLink::None, 1, 2), QString());
	QVERIFY(MapLink::url(MapLink::Google, -33.51, -70.25).endsWith("query=-33.510000,-70.250000"));

	EntryDetail detail;
	detail.latitude	 = -33.51;
	detail.longitude = -70.25;
	EntryModel::Item item;
	item.type = FileType::GT_IMAGE;
	const auto links = [&](MapLink::Service map) {
		QStringList result;
		for(const DetailPanel::Row &row : DetailPanel::rows(item, &detail, {{"Ort", "http://x"}}, 0, QString(), map)) if(!row.link.isEmpty()) result << row.link;
		return result;
	};
	QCOMPARE(links(MapLink::None).size(), 0);
	QCOMPARE(links(MapLink::OpenStreetMap).size(), 1);

	// in the pages, if wanted
	const QString file = mDir.filePath("map.thumbarium");
	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.create());
	const DataBase::Id folder = db.resolveFolderPath("CD", "a", FolderRecord::FR_CD, true);
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec(QString("INSERT INTO Entry (id, filename, folder, generictype, filesize, mtime) VALUES (1, 'a.jpg', %1, 1, 1, 1)").arg(folder)));
	MediaResult result;
	result.codec	 = "jpeg";
	result.latitude	 = -33.51;
	result.longitude = -70.25;
	QVERIFY(EntryDetail::save(&db, 1, result));
	HtmlExport::Options options;
	options.folder = mDir.path();
	options.title  = "Karte";
	options.map	   = MapLink::Google;
	HtmlExport with(file, options);
	QCOMPARE(runNow(with), Job::Succeeded);
	const QByteArray page = contentOf(QFileInfo(with.startPage()).path() + "/files/0/1.html");
	QVERIFY(page.contains("href=\"https://www.google.com/maps/search/?api=1&amp;query=-33.510000,-70.250000\""));
	options.positions = false;
	HtmlExport without(file, options);
	QCOMPARE(runNow(without), Job::Succeeded);
	QVERIFY(!contentOf(QFileInfo(without.startPage()).path() + "/files/0/1.html").contains("33.51"));
}

void TestUi::exportProtected()
{
	const QString file = mDir.filePath("exportsecret.thumbarium");
	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.create("password 1"));
	QVERIFY(TestFiles::selectTypes(db));
	ScanJob scan(file, mDir.filePath("export"), "Platte", FolderRecord::FR_HDD);
	QCOMPARE(runNow(scan), Job::Succeeded);
	HtmlExport::Options options;
	options.folder = mDir.path();
	options.title  = "geheim";
	HtmlExport job(file, options);
	QCOMPARE(runNow(job), Job::Succeeded);
	QDirIterator it(QFileInfo(job.startPage()).path() + "/pictures", {"*.jpg"}, QDir::Files, QDirIterator::Subdirectories);
	QVERIFY(it.hasNext());
	while(it.hasNext()) QVERIFY(!QImage(it.next()).isNull());		// opened
}

void TestUi::exportDialog()
{
	AppSettings().setValue("export/folder", mDir.path());
	ExportWin win({{"Alles", "Katalog", FolderRecord::TopLevel, {}}, {"Ein Medium", "CD", 5, {}}}, true);
	win.setAttribute(Qt::WA_DontShowOnScreen);
	win.show();
	shot(&win, "13-export");
	QCOMPARE(win.options().title, QString("Katalog"));
	win.findChild<QComboBox *>()->setCurrentIndex(1);
	QCOMPARE(win.options().title, QString("CD"));
	QCOMPARE(win.options().below, 5);
	QVERIFY(win.options().positions);
	AppSettings().setValue("export/folder", mDir.filePath("nowhere"));
	ExportWin wrong({{"Alles", "Katalog", FolderRecord::TopLevel, {}}}, false);
	wrong.setAttribute(Qt::WA_DontShowOnScreen);
	wrong.show();
	answer(150, QMessageBox::Ok);
	wrong.accept();
	QVERIFY(wrong.isVisible());
}

void TestUi::typeChoices()
{
	DataBase db;
	QVERIFY(db.init());
	db.setFile(mDir.filePath("types.thumbarium"));
	QVERIFY(db.create());
	const DataBase::Id folder = db.resolveFolderPath("CD", QString(), FolderRecord::FR_CD, true);
	MediumRecord	   record;
	record.folder  = folder;
	record.scanned = 5;
	QVERIFY(record.save(&db));

	// nothing is chosen in a new catalog, and nothing can be read
	{
		ScanWin scan(&db);
		QPushButton *start = nullptr;
		for(QPushButton *button : scan.findChildren<QPushButton *>()) if(button->text() == ScanWin::tr("Read")) start = button;
		for(QLineEdit *edit : scan.findChildren<QLineEdit *>()) if(edit->objectName().isEmpty()) edit->setText("x");
		QVERIFY(start != nullptr);
		QVERIFY(!start->isEnabled());
		QVERIFY(!scan.findChild<QLabel *>("nothing")->isHidden());
		scan.findChild<QCheckBox *>("ownTypes")->setChecked(true);
		scan.findChild<QTreeWidget *>("typeChoice")->topLevelItem(0)->setCheckState(0, Qt::Checked);
		QVERIFY(start->isEnabled());
		QVERIFY(scan.ownSelection().has_value());
		QVERIFY(scan.ownSelection()->contains("a.JPG"));
		QVERIFY(!scan.ownSelection()->contains("a.mkv"));
	}

	SettingsWin settings(&db);
	QTreeWidget *types = settings.findChild<QTreeWidget *>("typeChoice");
	types->findItems(FileType::name(FileType::GT_VIDEO), Qt::MatchExactly).value(0)->setCheckState(0, Qt::Checked);
	settings.findChild<QLineEdit *>("furtherTypes")->setText("*.ISO, exe");
	settings.accept();
	CatalogSettings saved;
	QVERIFY(saved.load(&db));
	QVERIFY(saved.selection().contains("a.mkv"));
	QVERIFY(saved.selection().contains("a.iso"));
	QVERIFY(saved.selection().contains("b.exe"));
	QVERIFY(!saved.selection().contains("a.jpg"));
	QVERIFY(!saved.selection().contains("README"));
	QVERIFY(!saved.selection().reads("a.iso"));
	QVERIFY(record.load(&db, folder));
	QCOMPARE(record.scanned, 0);		// has to be looked at again

	MediumWin medium(&db, folder);
	medium.findChild<QCheckBox *>("ownTypes")->setChecked(true);
	medium.findChild<QCheckBox *>("otherTypes")->setChecked(true);
	medium.accept();
	const std::optional<TypeSelection> own = CatalogSettings::ownSelection(&db, folder);
	QVERIFY(own.has_value());
	QVERIFY(own->others());
	QVERIFY(own->contains("README"));
	QVERIFY(own->contains("a.xyz"));
	QVERIFY(!own->contains("a.jpg"));		// it is one of a group
}

// A type is no longer chosen: the user decides what happens to the files
void TestUi::unwantedQuestion()
{
	QDir source(mDir.filePath("unwanted"));
	QVERIFY(source.mkpath("."));
	QVERIFY(TestFiles::write(source.filePath("a.txt"), "x"));
	QVERIFY(TestFiles::write(source.filePath("a.jpg"), TestFiles::encoded(TestFiles::picture(300, 200), "JPG")));
	const QString file = mDir.filePath("unwanted.thumbarium");
	if(MediumRecord::fromPath(source.path()).serials[MediumRecord::thisSystem()].isEmpty()) QSKIP("this system tells no serial number here");

	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	bool done = false;
	QVERIFY(win.startJob(new ScanJob(file, source.path(), "CD", FolderRecord::FR_HDD), [&done] { done = true; }));
	QTRY_VERIFY_WITH_TIMEOUT(done, 30000);
	QVERIFY(ready(win));

	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.open());
	TypeSelection photos;
	photos.add(FileType::GT_IMAGE);
	QVERIFY(TestFiles::selectTypes(db, photos));
	QTreeView *tree = win.findChild<QTreeView *>();
	tree->setCurrentIndex(tree->model()->index(0, 0, tree->model()->index(0, 0)));
	QVERIFY(ready(win));

	QString	   question;
	QTimer	   look;
	connect(&look, &QTimer::timeout, &win, [&] {
		QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
		if(box == nullptr) return;
		question = box->text();
		for(QAbstractButton *button : box->buttons()) if(button->text() == MainWin::tr("Remove from catalog")) button->click();
	});
	look.start(50);
	QVERIFY(QMetaObject::invokeMethod(&win, "refreshMedium"));
	QSqlQuery  query = db.newQuery();
	const auto files = [&query] { return (query.exec("SELECT count(*) FROM Entry") && query.next()) ? query.value(0).toInt() : -1; };
	QTRY_COMPARE_WITH_TIMEOUT(files(), 1, 20000);
	QVERIFY(question.contains("1"));
	query.finish();
	QTRY_VERIFY(win.findChild<JobBar *>()->isRunning() == false);
}

void TestUi::appearance()
{
	const auto dark = [] {
		const QPalette palette = QGuiApplication::palette();
		return palette.color(QPalette::Window).lightness() < palette.color(QPalette::WindowText).lightness();
	};
	Appearance::apply();		// as main() does, the style of Windows 10 is light until then
	MainWin win;
	show(win);
	const bool	 usual = dark();
	QList<QAction *> looks = win.findChild<QMenu *>("appearance")->actions();
	QCOMPARE(looks.size(), 3);
	QVERIFY(looks.at(0)->isChecked());
#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0) && defined(Q_OS_MACOS)
	QSKIP("needs a newer Qt");
#endif
	if(QGuiApplication::platformName() == "offscreen") {
#ifdef Q_OS_MACOS
		QSKIP("needs real windows");
#endif
	}
	looks.at(2)->trigger();
	QTRY_VERIFY(dark());
	QCOMPARE(Appearance::scheme(), Appearance::Dark);
	looks.at(1)->trigger();
	QTRY_VERIFY(!dark());
	looks.at(0)->trigger();
	QTRY_COMPARE(dark(), usual);
	QCOMPARE(Appearance::scheme(), Appearance::System);
}

void TestUi::aboutBox()
{
	MainWin win;
	show(win);
	qApp->setProperty("buildTime", "2026-12-23T10:20:30Z");
	QString text;
	QTimer::singleShot(300, &win, [&] {
		QMessageBox *box = win.findChild<QMessageBox *>();
		if(box == nullptr) return;
		text = box->text();
		shot(box, "9-about");
		box->close();
	});
	QVERIFY(QMetaObject::invokeMethod(&win, "about"));
	QVERIFY(text.contains(THUMBARIUM_VERSION));
	QVERIFY(text.contains(QLocale().toString(QDateTime(QDate(2026, 12, 23), QTime(10, 20, 30), QTimeZone::utc()).toLocalTime(), QLocale::ShortFormat)));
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

	SettingsWin settings(&db);
	settings.setAttribute(Qt::WA_DontShowOnScreen);
	settings.show();
	shot(&settings, "7-settings");
	settings.findChild<QTabWidget *>()->setCurrentIndex(1);
	shot(&settings, "7-settings-values");

	const DataBase::Id folder = db.resolveFolderPath("Fotos", QString());
	MediumWin medium(&db, folder);
	medium.setAttribute(Qt::WA_DontShowOnScreen);
	medium.show();
	shot(&medium, "8-medium");
}

// does nothing for a while
class WaitJob final : public Job
{
	public:
		explicit WaitJob(int ms) : mMs(ms) {}
		~WaitJob() override { stop(); }
		QString title() const override { return "Wait"; }

	protected:
		Result work() override
		{
			for(int i = 0; (i < mMs / 10) && !isCancelled(); i++) msleep(10);
			return isCancelled() ? Cancelled : Succeeded;
		}

	private:
		int mMs;
};

void TestUi::closeQuestionOutlivesJob()
{
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));

	QVERIFY(win.startJob(new WaitJob(200)));
	answer(600, QMessageBox::Yes);
	win.close();
	QVERIFY(!win.isVisible());

	// "No" leaves everything as it is
	win.show();
	QVERIFY(win.startJob(new WaitJob(500)));
	answer(100, QMessageBox::No);
	win.close();
	QVERIFY(win.isVisible());
	QTRY_VERIFY(!win.findChild<JobBar *>()->isRunning());
	QVERIFY(win.isVisible());
}

void TestUi::quitWhileRunning()
{
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));
	WaitJob *job = new WaitJob(3000);
	QVERIFY(win.startJob(job));

	// what closing all windows does if this one comes first
	answer(200, QMessageBox::No);
	win.close();
	QTest::qWait(400);
	QVERIFY(!job->isCancelled());
	answer(200, QMessageBox::Yes);
	win.close();
	QTRY_VERIFY(!win.isVisible());
}

static ScanOrder orderFor(const QString &path, const QString &name, const QString &disk = "one")
{
	ScanOrder order;
	order.name	 = name;
	order.path	 = path;
	order.type	 = FolderRecord::FR_FOLDER;
	order.volume = MediumRecord::fromPath(path);
	order.disks	 = QStringList{disk};		// these are all on the same one
	return order;
}

void TestUi::jobQueue()
{
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(2000, 1500), "JPG");
	QStringList		 paths;
	for(const char *name : {"q1", "q2", "q3"}) {
		QDir source(mDir.filePath(name));
		QVERIFY(source.mkpath("."));
		for(int i = 0; i < (paths.isEmpty() ? 300 : 5); i++) QVERIFY(TestFiles::write(source.filePath(QString("%1.jpg").arg(i)), jpeg));
		paths << source.path();
	}
	MainWin win;
	show(win);
	QVERIFY(create(win, mDir.filePath("queue.thumbarium")));
	const auto state = [&win](int i) { return win.queue()->orders().at(i).state; };

	win.enqueue(orderFor(paths.at(0), "Eins"));
	QVERIFY(win.findChild<JobsWin *>() == nullptr);		// one alone is seen in the status bar
	win.enqueue(orderFor(paths.at(1), "Zwei"));
	win.enqueue(orderFor(paths.at(2), "Drei"));
	answer(200, QMessageBox::Ok);
	win.enqueue(orderFor(paths.at(2), "Vier"));		// the same folder
	QCOMPARE(win.queue()->orders().size(), 3);
	JobsWin *jobs = win.findChild<JobsWin *>();
	QVERIFY((jobs != nullptr) && jobs->isVisible());
	QCOMPARE(state(0), ScanOrder::Running);
	QCOMPARE(state(1), ScanOrder::Waiting);
	QVERIFY(win.queue()->newNames().contains("Drei"));
	QVERIFY(win.findChild<QAction *>("closeCatalog")->isEnabled() == false);

	// the last one first, and the number of threads while it runs
	QTreeWidget *list = jobs->findChild<QTreeWidget *>("orders");
	QCOMPARE(list->topLevelItemCount(), 3);
	list->setCurrentItem(list->topLevelItem(2));
	jobs->findChild<QPushButton *>("up")->click();
	QCOMPARE(win.queue()->orders().at(1).name, QString("Drei"));
	list->setCurrentItem(list->topLevelItem(0));
	jobs->findChild<QSpinBox *>("threads")->setValue(1);
	QCOMPARE(win.queue()->orders().at(0).threads, 1);
	QTRY_VERIFY_WITH_TIMEOUT(win.queue()->orders().at(0).medium != 0, 20000);		// it is in the catalog now
	QTRY_VERIFY(!win.queue()->orders().at(0).text.isEmpty());
	QTRY_VERIFY(win.queue()->orders().at(0).item.endsWith(".jpg"));
	QTRY_VERIFY(list->topLevelItem(0)->text(4).endsWith(".jpg"));
	shot(jobs, "16-jobs");

	// the paused one makes room for the next
	jobs->findChild<QPushButton *>("pause")->click();
	QTRY_COMPARE_WITH_TIMEOUT(state(2), ScanOrder::Done, 30000);
	QCOMPARE(state(1), ScanOrder::Done);
	QCOMPARE(state(0), ScanOrder::Paused);
	QTRY_VERIFY(!win.findChild<JobBar *>()->isRunning());
	jobs->findChild<QPushButton *>("continueAll")->click();
	jobs->findChild<QSpinBox *>("threads")->setValue(0);
	QTRY_COMPARE_WITH_TIMEOUT(state(0), ScanOrder::Done, 60000);
	jobs->findChild<QPushButton *>("clear")->click();
	QVERIFY(win.queue()->orders().isEmpty());

	DataBase db;
	db.setFile(mDir.filePath("queue.thumbarium"));
	QVERIFY(db.init() && db.open());
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("SELECT count(*), sum(status <> 0) FROM Entry") && query.next());
	QCOMPARE(query.value(0).toInt(), 310);
	QCOMPARE(query.value(1).toInt(), 0);
	QVERIFY(query.exec("SELECT count(*) FROM Folder WHERE parent IS NULL") && query.next());
	QCOMPARE(query.value(0).toInt(), 3);
}

// Quitting keeps what is not done; the next time it waits for the user
void TestUi::queueIsRemembered()
{
	const QString file = mDir.filePath("remember.thumbarium");
	{
		MainWin win;
		show(win);
		QVERIFY(create(win, file));
		ScanOrder order = orderFor(mDir.filePath("q1"), "Eins");
		order.threads	= 1;
		order.drive		= Drive::Flash;
		win.enqueue(order);
		win.enqueue(orderFor(mDir.filePath("q2"), "Zwei"));
		answer(200, QMessageBox::Yes);
		win.close();
		QTRY_VERIFY_WITH_TIMEOUT(!win.isVisible(), 20000);
	}
	MainWin win;
	show(win);
	QVERIFY(open(win, file));
	QCOMPARE(win.queue()->count(ScanOrder::Paused), 2);
	QCOMPARE(win.queue()->orders().at(0).threads, 1);
	QCOMPARE(win.queue()->orders().at(0).drive, Drive::Flash);
	QCOMPARE(win.queue()->orders().at(1).drive, Drive::Automatic);
	QVERIFY(win.findChild<JobsWin *>()->isVisible());
	QTest::qWait(300);
	QVERIFY(!win.findChild<JobBar *>()->isRunning());
	win.findChild<JobsWin *>()->findChild<QPushButton *>("continueAll")->click();
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->count(ScanOrder::Done), 2, 60000);

	// what was chosen applies to the next refresh as well, and is forgotten with the medium
	const ScanOrder	   first  = win.queue()->orders().at(0);
	const auto		   drive  = [&win] { return win.queue()->orders().constLast().drive; };
	QCOMPARE(DriveBox::remembered(first.token), Drive::Flash);
	win.findChild<JobsWin *>()->findChild<QPushButton *>("clear")->click();
	QTreeView *tree = win.findChild<QTreeView *>();
	QTRY_COMPARE(tree->model()->rowCount(tree->model()->index(0, 0)), 2);
	tree->setCurrentIndex(tree->model()->index(0, 0, tree->model()->index(0, 0)));
	QCOMPARE(tree->currentIndex().data(FolderModel::IdRole).toLongLong(), static_cast<qlonglong>(first.medium));
	QVERIFY(QMetaObject::invokeMethod(&win, "refreshMedium"));
	QTRY_COMPARE(win.queue()->orders().size(), 1);
	QCOMPARE(drive(), Drive::Flash);
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->count(ScanOrder::Done), 1, 60000);
	DriveBox::remember(first.token, Drive::Automatic);
	QCOMPARE(DriveBox::remembered(first.token), Drive::Automatic);
}

// A medium is known by its number: another name changes nothing for what is being read
void TestUi::renameWhileReading()
{
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(2000, 1500), "JPG");
	QDir			 source(mDir.filePath("renamed"));
	QVERIFY(source.mkpath("sub"));
	for(int i = 0; i < 300; i++) QVERIFY(TestFiles::write(source.filePath(QString((i % 2) ? "%1.jpg" : "sub/%1.jpg").arg(i)), jpeg));

	const QString file = mDir.filePath("renaming.thumbarium");
	MainWin		  win;
	show(win);
	QVERIFY(create(win, file));
	ScanOrder order = orderFor(source.path(), "Eins");
	order.threads	= 1;
	win.enqueue(order);
	const auto first = [&win] { return win.queue()->orders().at(0); };
	QTRY_VERIFY_WITH_TIMEOUT((first().medium != 0) && first().item.endsWith(".jpg"), 30000);
	const DataBase::Id medium = first().medium;

	QTreeView *tree = win.findChild<QTreeView *>();
	const auto select = [&] {
		const QModelIndex index = tree->model()->index(0, 0, tree->model()->index(0, 0));
		tree->setCurrentIndex(index);
		return index.data(FolderModel::IdRole).toLongLong() == static_cast<qlonglong>(medium);
	};
	bool	   types = true;
	const auto rename = [&](const QString &name) {
		QTimer::singleShot(100, &win, [&types, name] {
			MediumWin *dialog = qobject_cast<MediumWin *>(QApplication::activeModalWidget());
			if(dialog == nullptr) return;
			types = dialog->findChild<TypeSelector *>()->isEnabled();
			dialog->findChild<QLineEdit *>()->setText(name);
			dialog->accept();
			if(dialog->isVisible()) dialog->reject();
		});
		return QMetaObject::invokeMethod(&win, "editMedium");
	};
	DataBase db;
	db.setFile(file);
	QVERIFY(db.init() && db.open());
	const auto value = [&db](const QString &sql) {
		QSqlQuery query = db.newQuery();
		return (query.exec(sql) && query.next()) ? query.value(0).toString() : QString("failed");
	};
	const QString names = "SELECT group_concat(name) FROM Folder WHERE parent IS NULL";

	QTRY_VERIFY(select());
	QTRY_VERIFY(win.findChild<QAction *>("editMedium")->isEnabled());
	QVERIFY(rename("Zwei"));
	QVERIFY(!types);		// these are in use
	QCOMPARE(first().state, ScanOrder::Running);
	QCOMPARE(value(names), QString("Zwei"));
	QCOMPARE(first().name, QString("Zwei"));
	QTRY_VERIFY(win.findChild<JobBar *>()->toolTip().contains("Zwei") || win.findChild<JobBar *>()->isRunning());
	QTRY_COMPARE(tree->model()->index(0, 0, tree->model()->index(0, 0)).data().toString(), QString("Zwei"));

	// paused, renamed, continued
	win.showJobs();
	JobsWin		*jobs = win.findChild<JobsWin *>();
	QTreeWidget *list = jobs->findChild<QTreeWidget *>("orders");
	list->setCurrentItem(list->topLevelItem(0));
	jobs->findChild<QPushButton *>("pause")->click();
	QTRY_COMPARE_WITH_TIMEOUT(first().state, ScanOrder::Paused, 30000);
	QVERIFY(value("SELECT count(*) FROM Entry WHERE status <> 0").toInt() > 0);
	QTRY_VERIFY(!win.findChild<JobBar *>()->isRunning() && ready(win));
	QVERIFY(select());
	QVERIFY(rename("Drei"));
	QVERIFY(types);
	jobs->findChild<QPushButton *>("continueAll")->click();
	QTRY_COMPARE_WITH_TIMEOUT(first().state, ScanOrder::Done, 60000);
	QCOMPARE(value(names), QString("Drei"));
	QCOMPARE(value("SELECT count(*) FROM Entry"), QString("300"));
	QCOMPARE(value("SELECT count(*) FROM Entry WHERE status <> 0"), QString("0"));
	QCOMPARE(value("SELECT count(*) FROM Folder"), QString("2"));

	// refreshing asks nothing, as nothing is new or missing; renamed meanwhile as well
	jobs->findChild<QPushButton *>("clear")->click();
	QVERIFY(ready(win) && select());
	const QString ids = value("SELECT sum(id) FROM Entry");
	QVERIFY(QMetaObject::invokeMethod(&win, "refreshMedium"));
	QVERIFY(rename("Vier"));
	QTRY_COMPARE_WITH_TIMEOUT(first().state, ScanOrder::Done, 60000);
	QCOMPARE(value(names), QString("Vier"));
	QCOMPARE(value("SELECT sum(id) FROM Entry"), ids);
	QCOMPARE(value("SELECT count(*) FROM Entry WHERE status = 0"), QString("300"));
	ScanJob::Summary summary;
	ScanJob			 again(file, source.path(), medium, [&summary](const ScanJob::Summary &found) {
		 summary = found;
		 return ScanJob::Cancel;
	 });
	again.start();
	QVERIFY(again.wait(60000));
	QCOMPARE(again.summary().added + again.summary().missing + again.summary().changed, 0);
}

void TestUi::renameFolder()
{
	QDir source(mDir.filePath("folders"));
	QVERIFY(source.mkpath("old") && source.mkpath("other"));
	QVERIFY(TestFiles::write(source.filePath("old/a.jpg"), TestFiles::encoded(TestFiles::picture(400, 300), "JPG")));
	QVERIFY(TestFiles::write(source.filePath("other/b.jpg"), TestFiles::encoded(TestFiles::picture(400, 300, 1), "JPG")));
	const QString file = mDir.filePath("folders.thumbarium");
	MainWin		  win;
	show(win);
	QVERIFY(create(win, file));
	win.enqueue(orderFor(source.path(), "M"));
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->count(ScanOrder::Done), 1, 30000);
	QVERIFY(ready(win));

	QTreeView *tree	 = win.findChild<QTreeView *>();
	QAction	  *action = win.findChild<QAction *>("renameFolder");
	const auto medium = [&] { return tree->model()->index(0, 0, tree->model()->index(0, 0)); };
	const auto folder = [&](const QString &name) {
		for(int i = 0; i < tree->model()->rowCount(medium()); i++) if(tree->model()->index(i, 0, medium()).data().toString() == name) return tree->model()->index(i, 0, medium());
		return QModelIndex();
	};
	QTRY_VERIFY(medium().isValid());
	tree->setCurrentIndex(medium());
	QVERIFY(!action->isEnabled());		// that is done in its window
	QTRY_VERIFY(folder("old").isValid());
	tree->setCurrentIndex(folder("old"));
	QTRY_VERIFY(action->isEnabled());

	// what was chosen for duplicates stays with the folder
	const DataBase::Id id	  = folder("old").data(FolderModel::IdRole).toLongLong();
	const FolderModel *model = qobject_cast<FolderModel *>(tree->model());
	const auto		   loaded = [&] { return DuplicateChoice::load(file, *model->tree()); };
	DuplicateChoice	   choice;
	choice.folders.insert(id, false);
	choice.save(file, *model->tree());
	QVERIFY(loaded().folders.contains(id));

	const auto rename = [&](const QString &name) {
		QTimer::singleShot(100, &win, [this, name] {
			QInputDialog *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
			if(dialog == nullptr) return;
			dialog->setTextValue(name);
			shot(dialog, "17-rename-folder");
			dialog->accept();
		});
		action->trigger();
	};
	answer(1500, QMessageBox::Ok);
	rename("other");
	QTest::qWait(2000);
	QVERIFY(QApplication::activeModalWidget() == nullptr);
	QVERIFY(folder("old").isValid());

	rename("new");
	QTRY_VERIFY(folder("new").isValid());
	QVERIFY(!folder("old").isValid());
	QCOMPARE(tree->currentIndex().data().toString(), QString("new"));
	QTRY_VERIFY(loaded().folders.contains(id));
	QVERIFY(source.exists("old"));		// nothing happens to the medium
}

// Media on different drives are read at the same time, those on the same one are not
void TestUi::parallelMedia()
{
	const QString file = mDir.filePath("parallel.thumbarium");
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	const auto state = [&win](int i) { return win.queue()->orders().at(i).state; };
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(2000, 1500), "JPG");
	for(const char *name : {"p1", "p2", "p3", "p4"}) {
		QDir source(mDir.filePath(name));
		QVERIFY(source.mkpath("."));
		for(int i = 0; i < 150; i++) QVERIFY(TestFiles::write(source.filePath(QString("%1.jpg").arg(i)), jpeg));
	}
	AppSettings().setValue("parallelMedia", 2);
	win.enqueue(orderFor(mDir.filePath("p1"), "Eins", "a"));
	win.enqueue(orderFor(mDir.filePath("p2"), "Zwei", "a"));
	win.enqueue(orderFor(mDir.filePath("p3"), "Drei", "b"));
	win.enqueue(orderFor(mDir.filePath("p4"), "Vier", "c"));
	QCOMPARE(state(0), ScanOrder::Running);
	QCOMPARE(state(1), ScanOrder::Waiting);		// the same drive
	QCOMPARE(state(2), ScanOrder::Running);
	QCOMPARE(state(3), ScanOrder::Waiting);		// too many
	JobsWin *jobs = win.findChild<JobsWin *>();
	jobs->findChild<QSpinBox *>("parallel")->setValue(3);
	QCOMPARE(state(3), ScanOrder::Running);
	QCOMPARE(state(1), ScanOrder::Waiting);
	QTRY_VERIFY(!win.queue()->orders().at(3).text.isEmpty());
	QTest::qWait(300);
	shot(jobs, "17-parallel");
	shot(&win, "18-parallel-window");
	QVERIFY(!win.findChild<QAction *>("closeCatalog")->isEnabled());

	// one of them alone
	QTreeWidget *list = jobs->findChild<QTreeWidget *>("orders");
	list->setCurrentItem(list->topLevelItem(2));
	if(state(2) == ScanOrder::Running) jobs->findChild<QPushButton *>("pause")->click();
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->count(ScanOrder::Running) + win.queue()->count(ScanOrder::Waiting), 0, 60000);
	QVERIFY((state(2) == ScanOrder::Paused) || (state(2) == ScanOrder::Done));
	win.findChild<JobsWin *>()->findChild<QPushButton *>("continueAll")->click();
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->count(ScanOrder::Done), 4, 60000);
	QTRY_VERIFY(!win.findChild<JobBar *>()->isRunning());
	AppSettings().remove("parallelMedia");

	DataBase db;
	db.setFile(file);
	QVERIFY(db.init() && db.open());
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("SELECT count(*), sum(status <> 0), (SELECT count(DISTINCT entry) FROM Preview) FROM Entry") && query.next());
	QCOMPARE(query.value(0).toInt(), 600);
	QCOMPARE(query.value(1).toInt(), 0);
	QCOMPARE(query.value(2).toInt(), 600);

	// quitting stops all of them
	win.findChild<JobsWin *>()->findChild<QPushButton *>("clear")->click();
	win.enqueue(orderFor(mDir.filePath("q1"), "Fuenf", "a"));
	win.enqueue(orderFor(mDir.filePath("p1/."), "Sechs", "b"));
	QCOMPARE(win.queue()->count(ScanOrder::Running), 2);
	answer(200, QMessageBox::Yes);
	win.close();
	QTRY_VERIFY_WITH_TIMEOUT(!win.isVisible(), 20000);
}

// After reading it says which files are damaged, and why
void TestUi::unreadableList()
{
	QDir source(mDir.filePath("damaged"));
	QVERIFY(source.mkpath("sub"));
	QVERIFY(TestFiles::write(source.filePath("good.pdf"), TestFiles::pdf(2, 300, 400)));
	QVERIFY(TestFiles::write(source.filePath("sub/bad.pdf"), "nothing"));
	MainWin win;
	show(win);
	QVERIFY(create(win, mDir.filePath("damaged.thumbarium")));
	win.enqueue(orderFor(source.path(), "Eins"));
	QVERIFY(win.findChild<QToolButton *>("jobs")->isVisibleTo(&win));		// also for one alone
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Done, 30000);
	QTRY_VERIFY(win.findChild<UnreadableWin *>() != nullptr);
	UnreadableWin *window = win.findChild<UnreadableWin *>();
	QVERIFY(window->isVisible());
	QTreeWidget *files = window->findChild<QTreeWidget *>("files");
	QTRY_COMPARE(files->topLevelItemCount(), 1);
	QCOMPARE(files->topLevelItem(0)->text(0), QString("bad.pdf"));
	QVERIFY(!files->topLevelItem(0)->text(1).isEmpty());
	QCOMPARE(files->topLevelItem(0)->text(2), QString("Eins / sub"));
	shot(window, "19-unreadable");
	window->close();

	// and again whenever somebody asks
	win.findChild<QAction *>("showJobs")->trigger();
	win.findChild<JobsWin *>()->findChild<QPushButton *>("unreadable")->click();
	QVERIFY(window->isVisible());
	QTRY_COMPARE(files->topLevelItemCount(), 1);
	window->close();

	// Refreshing tries them once more, though the file is still the same: as if this
	// version could read what an older one could not
	{
		DataBase db;
		db.setFile(mDir.filePath("damaged.thumbarium"));
		QVERIFY(db.init() && db.open());
		QSqlQuery query = db.newQuery();
		QVERIFY(query.exec("UPDATE Entry SET status = 3, error = 'old', fingerprint = x'01' WHERE filename IN ('good.pdf', 'bad.pdf')"));
	}
	QTreeView *tree = win.centralWidget()->findChild<QTreeView *>();
	QTRY_VERIFY(tree->model()->rowCount(tree->model()->index(0, 0)) == 1);
	tree->setCurrentIndex(tree->model()->index(0, 0, tree->model()->index(0, 0)));
	win.findChild<QAction *>("refresh")->trigger();
	QTRY_VERIFY_WITH_TIMEOUT(window->isVisible(), 30000);
	QTRY_COMPARE(files->topLevelItemCount(), 1);
	QCOMPARE(files->topLevelItem(0)->text(0), QString("bad.pdf"));
	QVERIFY(files->topLevelItem(0)->text(1) != "old");
}

// Nobody was there when it was done: it is shown the next time, until somebody closes it
void TestUi::unseenProblems()
{
	// as it was stored at first, and what belongs to an encrypted catalog
	const QString early = "early-token", key = "reports/" + early + "/folders";
	for(const QStringList &folders : {QStringList{"C:/one"}, QStringList{"C:/one", "D:/two, three"}}) {
		AppSettings().setValue(key, folders);
		QCOMPARE(ScanReport::folders(early), folders);
		QVERIFY(ScanReport::isReadable(early));
	}
	AppSettings().setValue(key, "sealed:AAAA");
	QVERIFY(ScanReport::folders(early).isEmpty() && !ScanReport::isReadable(early));
	ScanReport::forget(early);
	QVERIFY(ScanReport::isReadable(early));

	QDir source(mDir.filePath("unseen"));
	QVERIFY(source.mkpath("."));
	QVERIFY(TestFiles::write(source.filePath("good.pdf"), TestFiles::pdf(2, 300, 400)));
	QVERIFY(TestFiles::write(source.filePath("bad.pdf"), "nothing"));
	const QString catalog = mDir.filePath("unseen.thumbarium");
	QString		  token;
	{
		MainWin win;
		show(win);
		QVERIFY(create(win, catalog));
		win.enqueue(orderFor(source.path(), "Nachts"));
		QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Done, 30000);
		token = win.queue()->orders().at(0).token;
		QTRY_VERIFY((win.findChild<UnreadableWin *>() != nullptr) && win.findChild<UnreadableWin *>()->isVisible());
		QVERIFY(ScanReport::isUnseen(token));
		win.close();			// that is not the user who has looked at it
		QTRY_VERIFY(!win.isVisible());
	}
	QVERIFY(ScanReport::isUnseen(token));
	ScanReport::setFolders(token, {"locked/away"});		// is not in the catalog
	{
		MainWin win;
		show(win);
		QVERIFY(open(win, catalog));
		QTRY_VERIFY((win.findChild<UnreadableWin *>() != nullptr) && win.findChild<UnreadableWin *>()->isVisible());
		UnreadableWin *window = win.findChild<UnreadableWin *>();
		QTreeWidget	  *files  = window->findChild<QTreeWidget *>("files");
		QTRY_COMPARE(files->topLevelItemCount(), 2);
		QVERIFY(files->topLevelItem(0)->text(2).contains("away"));
		QCOMPARE(files->topLevelItem(1)->text(0), QString("bad.pdf"));
		window->close();
		QVERIFY(!ScanReport::isUnseen(token));
		QCOMPARE(ScanReport::folders(token).size(), 1);		// for whoever asks later
		win.close();
	}
	{
		MainWin win;
		show(win);
		QVERIFY(open(win, catalog));
		QTest::qWait(1000);
		QVERIFY(win.findChild<UnreadableWin *>() == nullptr);
	}
	ScanReport::forget(token);
	QVERIFY(ScanReport::folders(token).isEmpty());
}

// From a catalog that everybody can read to one that nobody can, then another password.
// What the settings knew goes with it, and cannot be read there any more.
void TestUi::encryptCatalog()
{
	QDir source(mDir.filePath("Geheimordner"));
	QVERIFY(source.mkpath("Unterordner"));
	QVERIFY(TestFiles::write(source.filePath("Unterordner/Brief.pdf"), TestFiles::pdf(2, 300, 400)));
	const QString before = mDir.filePath("before.thumbarium"), after = mDir.filePath("after.thumbarium");
	const auto	  settings = [] {
		AppSettings().sync();
		QFile file(AppSettings::fileName());
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
	};
	const auto content = [](const QString &name) {
		QFile file(name);
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
	};

	MainWin win;
	show(win);
	QVERIFY(create(win, before));
	QAction *encrypt = win.findChild<QAction *>("encryptCatalog"), *change = win.findChild<QAction *>("changePassword");
	QVERIFY(encrypt->isEnabled() && !change->isEnabled());
	win.enqueue(orderFor(source.path(), "Privatplatte"));
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Done, 30000);
	const QString token = win.queue()->orders().at(0).token;
	ScanReport::setFolders(token, {"Sperrordner"});
	ScanQueue *queue = const_cast<ScanQueue *>(win.queue());
	queue->removeFinished();
	ScanOrder waiting = orderFor(source.path(), "Zweitplatte");
	waiting.state	  = ScanOrder::Paused;
	queue->add(waiting);
	QVERIFY(ready(win));
	QTRY_VERIFY(encrypt->isEnabled());
	QVERIFY(settings().contains("Zweitplatte") && settings().contains("Sperrordner"));

	QString		next = "geheim 123", present;
	int			told = 0;
	QTimer		clicker;
	bool		alone = false;		// nothing can be changed while it is copied
	connect(&clicker, &QTimer::timeout, &win, [&] {
		QWidget *modal = QApplication::activeModalWidget();
		if(qobject_cast<QProgressDialog *>(modal) && !win.isEnabled()) {
			win.close();
			alone = win.isVisible();
		}
		if(PasswordWin *password = qobject_cast<PasswordWin *>(modal)) {
			if(QLineEdit *old = password->findChild<QLineEdit *>("old")) old->setText(present);
			password->findChild<QLineEdit *>("first")->setText(next);
			password->findChild<QLineEdit *>("second")->setText(next);
			password->accept();
		} else if(QFileDialog *place = qobject_cast<QFileDialog *>(modal)) {
			place->findChild<QLineEdit *>("fileNameEdit")->setText(after);
			QMetaObject::invokeMethod(place, "accept");
		} else if(QMessageBox *box = qobject_cast<QMessageBox *>(modal)) {
			told++;
			box->accept();
		}
	});
	clicker.start(50);
	encrypt->trigger();
	QTRY_VERIFY_WITH_TIMEOUT(DataBase::isWhollyEncrypted(after) && change->isEnabled() && (told == 1), 60000);
	QVERIFY(!encrypt->isEnabled());
	QVERIFY(alone && win.isEnabled());
	QVERIFY(win.windowTitle().contains("after"));
	QVERIFY(QFile::exists(before));				// only the user deletes that
	QVERIFY(content(before).contains("Brief.pdf"));
	QVERIFY(!content(after).contains("Brief.pdf"));
	QCOMPARE(QDir(mDir.path()).entryList({"*.new", "*.old"}).size(), 0);

	QCOMPARE(win.queue()->orders().size(), 1);
	QCOMPARE(win.queue()->orders().at(0).name, QString("Zweitplatte"));
	QCOMPARE(ScanReport::folders(token), QStringList("Sperrordner"));
	const auto hidden = [&] {
		const QByteArray all = settings();
		for(const char *word : {"Zweitplatte", "Sperrordner", "Privatplatte", "Geheimordner", "Unterordner"}) if(all.contains(word)) return false;
		return true;
	};
	QVERIFY(hidden());

	// a wrong one changes nothing
	present = "falsch 123";
	next	= "anders 456";
	change->trigger();
	QTRY_COMPARE_WITH_TIMEOUT(told, 2, 60000);
	QTRY_VERIFY(change->isEnabled());
	present = "geheim 123";
	change->trigger();
	const auto opens = [&after](const QString &password) {
		DataBase db;		// not known to the program, unlike the one that is open
		db.setFile(after);
		return db.init() && db.open(password);
	};
	QTRY_VERIFY_WITH_TIMEOUT(change->isEnabled() && opens("anders 456"), 60000);
	QVERIFY(!opens("geheim 123"));
	QCOMPARE(told, 2);
	QCOMPARE(win.queue()->orders().size(), 1);
	QCOMPARE(ScanReport::folders(token), QStringList("Sperrordner"));
	QVERIFY(hidden());
	clicker.stop();

	win.findChild<QAction *>("closeCatalog")->trigger();
	QVERIFY(ScanReport::folders(token).isEmpty());		// not without the password
	QVERIFY(win.useCatalog(after, false, "anders 456"));
	QCOMPARE(win.queue()->orders().size(), 1);
	QCOMPARE(ScanReport::folders(token), QStringList("Sperrordner"));
	ScanReport::forget(token);
}

// Other sizes for what is in the catalog already: not wanted at first, then with the button,
// and larger ones with the medium
void TestUi::smallerPictures()
{
	QDir source(mDir.filePath("sizes"));
	QVERIFY(source.mkpath("."));
	QVERIFY(TestFiles::write(source.filePath("a.jpg"), TestFiles::encoded(TestFiles::picture(1600, 800), "JPG")));
	const QString file = mDir.filePath("sizes.thumbarium");
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	win.enqueue(orderFor(source.path(), "Sizes"));
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Done, 30000);
	QAction *settings = win.findChild<QAction *>("catalogSettings");
	QTRY_VERIFY(settings->isEnabled());
	const auto number = [&file](const QString &sql) {
		DataBase db;
		db.setFile(file);
		if(!db.init() || !db.open()) return -1;
		QSqlQuery query = db.newQuery();
		return (query.exec(sql) && query.next()) ? query.value(0).toInt() : -1;
	};
	const QString width = "SELECT width FROM Preview WHERE kind = 1";
	QCOMPARE(number(width), 800);

	int	   size = 640, asked = 0;		// 0: only the button
	bool   yes	= false;
	QTimer clicker;
	connect(&clicker, &QTimer::timeout, &win, [&] {
		QWidget *modal = QApplication::activeModalWidget();
		if(SettingsWin *dialog = qobject_cast<SettingsWin *>(modal)) {
			if(size == 0) {
				QMetaObject::invokeMethod(dialog->findChild<QPushButton *>("shrinkAll"), "click", Qt::QueuedConnection);		// it asks, and this timer has to answer
				return;
			}
			QTreeWidget *types = dialog->findChild<QTreeWidget *>("types");
			types->setCurrentItem(types->findItems(FileType::name(FileType::GT_IMAGE), Qt::MatchExactly).value(0));
			QComboBox *box = dialog->findChild<QComboBox *>("previewSize");
			if(box->findData(size) < 0) box->addItem(QString::number(size), size);
			box->setCurrentIndex(box->findData(size));
			QMetaObject::invokeMethod(dialog, &SettingsWin::accept, Qt::QueuedConnection);
		} else if(QMessageBox *box = qobject_cast<QMessageBox *>(modal)) {
			asked++;
			box->button(yes ? QMessageBox::Yes : QMessageBox::No)->click();
		}
	});
	clicker.start(50);
	settings->trigger();
	QCOMPARE(asked, 1);
	QTRY_VERIFY(settings->isEnabled());
	QCOMPARE(number(width), 800);

	yes	 = true;
	size = 0;
	settings->trigger();
	QCOMPARE(asked, 2);
	QTRY_VERIFY_WITH_TIMEOUT(settings->isEnabled() && (number(width) == 640), 30000);

	size = 320;
	settings->trigger();
	QCOMPARE(asked, 3);
	QTRY_VERIFY_WITH_TIMEOUT(settings->isEnabled() && (number(width) == 320), 30000);
	QCOMPARE(number("SELECT count(*) FROM Entry WHERE status <> 0"), 0);

	size = 1200;
	settings->trigger();
	QCOMPARE(asked, 4);
	QTRY_VERIFY_WITH_TIMEOUT(settings->isEnabled() && (number("SELECT count(*) FROM Entry WHERE status = 5") == 1), 30000);
	QCOMPARE(number(width), 320);		// until the medium is refreshed
}

// Each letter once in a menu, also with the entries that are not always there
void TestUi::menuKeys()
{
	for(const QString &language : {QString("de"), QString("en")}) {
		QTranslator texts;
		QVERIFY(texts.load("thumbarium_" + language, TRANSLATIONS));
		QCoreApplication::installTranslator(&texts);
		{
			MainWin win;
			const QList<QAction *> menus = win.menuBar()->actions();
			for(const QAction *menu : menus) {
				QHash<QChar, QString> keys;
				for(const QAction *action : menu->menu()->actions()) {
					const QString	text = action->text();
					const qsizetype at	 = text.indexOf('&');
					if(at < 0) continue;
					const QChar key = text.at(at + 1).toLower();
					QVERIFY2(!keys.contains(key), qPrintable(language + ": " + keys.value(key) + " / " + text));
					keys.insert(key, text);
				}
			}
		}
		QCoreApplication::removeTranslator(&texts);
	}
}

// It lets others go first and starts as soon as it is there
void TestUi::missingMedium()
{
	QDir dir(mDir.path());
	QVERIFY(dir.mkpath("m1"));
	for(int i = 0; i < 3; i++) QVERIFY(TestFiles::write(mDir.filePath(QString("m1/%1.txt").arg(i)), "x"));
	MainWin win;
	show(win);
	QVERIFY(create(win, mDir.filePath("missing.thumbarium")));
	ScanOrder order = orderFor(mDir.filePath("m1"), "Eins");
	order.disks.clear();
	QVERIFY(dir.rename("m1", "m1-away"));
	win.enqueue(order);
	QTRY_VERIFY(win.queue()->orders().at(0).missing);
	QVERIFY(win.findChild<JobsWin *>()->isVisible());
	QTRY_VERIFY(win.findChild<JobBar *>()->isVisible());		// also when nothing runs
	QVERIFY(!win.findChild<QToolButton *>("job")->isVisible());
	win.enqueue(orderFor(mDir.filePath("q2"), "Zwei"));
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(1).state, ScanOrder::Done, 30000);
	QCOMPARE(win.queue()->orders().at(0).state, ScanOrder::Waiting);
	QVERIFY(dir.rename("m1-away", "m1"));
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Done, 30000);
}

// Nothing may start behind a dialog that needs the catalog for itself
void TestUi::waitsForDialogs()
{
	QVERIFY(QDir(mDir.path()).mkpath("d1"));
	QVERIFY(TestFiles::write(mDir.filePath("d1/a.txt"), "x"));
	MainWin win;
	show(win);
	QVERIFY(create(win, mDir.filePath("dialogs.thumbarium")));
	bool			 waited = false;
	const ScanOrder	 order	= orderFor(mDir.filePath("d1"), "Eins");
	QTimer::singleShot(300, &win, [&] {
		win.enqueue(order);
		waited = (win.queue()->orders().at(0).state == ScanOrder::Waiting) && (QApplication::activeModalWidget() != nullptr);
		if(QApplication::activeModalWidget() != nullptr) QApplication::activeModalWidget()->close();
	});
	QVERIFY(QMetaObject::invokeMethod(&win, "editSettings"));
	QVERIFY(waited);
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Done, 30000);
}

static bool pictures(const QString &path, int count)
{
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(2000, 1500), "JPG");
	bool			 ok	  = QDir().mkpath(path);

	for(int i = 0; i < count; i++) ok = ok && TestFiles::write(QDir(path).filePath(QString("%1.jpg").arg(i)), jpeg);
	return ok;
}

// The first CD is paused, the second one is in the same drive now
void TestUi::otherDiscSameDrive()
{
	const QString drive = mDir.filePath("drive"), id = ".thumbarium-id";
	QVERIFY(pictures(drive, 300) && MediumRecord::writeMark(drive, id, MediumRecord::newMark()));
	MainWin win;
	show(win);
	QVERIFY(create(win, mDir.filePath("discs.thumbarium")));
	ScanOrder one = orderFor(drive, "CD 1");
	one.volume	  = MediumRecord::fromPath(drive, id);
	win.enqueue(one);
	QTRY_VERIFY_WITH_TIMEOUT(win.queue()->orders().at(0).medium != 0, 20000);
	win.findChild<QToolButton *>("job")->click();
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Paused, 20000);

	QVERIFY(QDir(drive).removeRecursively());
	QVERIFY(pictures(drive, 3) && MediumRecord::writeMark(drive, id, MediumRecord::newMark()));
	ScanOrder two = orderFor(drive, "CD 2");
	two.volume	  = MediumRecord::fromPath(drive, id);
	win.enqueue(two);
	QCOMPARE(win.queue()->orders().size(), 2);
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(1).state, ScanOrder::Done, 20000);
	QCOMPARE(win.queue()->orders().at(0).state, ScanOrder::Paused);
}

// A copied disk gets a number of its own while it is read, and is known by that afterwards
void TestUi::copyGoesOn()
{
	const QString first = mDir.filePath("original"), copy = mDir.filePath("copy"), id = ".thumbarium-id", file = mDir.filePath("copy.thumbarium");
	QVERIFY(pictures(first, 3) && pictures(copy, 400));
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	{
		DataBase db;
		db.setFile(file);
		QVERIFY(db.init() && db.open());
		db.getSettings()->setMarks(CatalogSettings::AllMarks);
		QVERIFY(db.getSettings()->save(&db));
	}
	ScanOrder one = orderFor(first, "Original");
	one.volume	  = MediumRecord::fromPath(first, id);
	win.enqueue(one);
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Done, 20000);
	QVERIFY(QFile::copy(QDir(first).filePath(id), QDir(copy).filePath(id)));
	const QString before = MediumRecord::readMark(copy, id);
	ScanOrder two = orderFor(copy, "Kopie");
	two.volume	  = MediumRecord::fromPath(copy, id);
	win.enqueue(two);
	QTRY_VERIFY_WITH_TIMEOUT(win.queue()->orders().at(1).volume.mark != before, 30000);
	win.findChild<QToolButton *>("job")->click();
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(1).state, ScanOrder::Paused, 20000);
	QCOMPARE(win.queue()->orders().at(1).volume.mark, MediumRecord::readMark(copy, id));
	win.findChild<QToolButton *>("job")->click();
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(1).state, ScanOrder::Done, 30000);
}

// Something is still being written, and the drive of an order is found just then
void TestUi::nothingStartsWhileClosing()
{
	const QString file = mDir.filePath("closing.thumbarium"), source = mDir.filePath("closing");
	QVERIFY(pictures(source, 50));
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	ScanOrder order = orderFor(source, "Eins");
	order.disks.clear();
	const auto writeSlowly = [&win] { win.write([](DataBase &) { QThread::msleep(400); return true; }, [](bool) {}); };

	writeSlowly();
	win.enqueue(order);
	QVERIFY(QMetaObject::invokeMethod(&win, "closeCatalog"));
	QVERIFY(!win.findChild<JobBar *>()->isRunning());
	QVERIFY(open(win, file));
	QCOMPARE(win.queue()->count(ScanOrder::Paused), 1);		// it is remembered

	writeSlowly();
	win.findChild<QToolButton *>("job")->click();
	win.close();
	QVERIFY(!win.isVisible());
	QTest::qWait(500);
	QVERIFY(!win.findChild<JobBar *>()->isRunning());
	QCOMPARE(win.queue()->count(ScanOrder::Paused), 1);
}

// What a job that runs alone asks afterwards belongs to it, the queue has to wait
void TestUi::exclusiveComesFirst()
{
	const QString file = mDir.filePath("alone.thumbarium"), source = mDir.filePath("alone");
	QVERIFY(pictures(source, 3));
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	bool	   second = false;
	const auto job	  = [&file] { return new OutdateJob(file, CatalogSettings(), CatalogSettings()); };
	QVERIFY(win.startJob(job(), [&] {
		QTest::qWait(300);		// as a question would
		second = win.startJob(job());
	}));
	win.enqueue(orderFor(source, "Eins"));
	QTRY_VERIFY(second);
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Done, 20000);
}

void TestUi::oneMediumWithoutList()
{
	const QString source = mDir.filePath("single");
	QVERIFY(pictures(source, 300));
	MainWin win;
	show(win);
	QVERIFY(create(win, mDir.filePath("single.thumbarium")));
	win.enqueue(orderFor(source, "Eins"));
	QTRY_VERIFY_WITH_TIMEOUT(win.queue()->orders().at(0).medium != 0, 20000);
	win.findChild<QToolButton *>("job")->click();
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Paused, 20000);
	win.findChild<QToolButton *>("job")->click();
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Done, 30000);
	QVERIFY(win.findChild<JobsWin *>() == nullptr);
}

// The medium is in the catalog, but the program was gone before its order knew that
void TestUi::crashWhileEntering()
{
	const QString file = mDir.filePath("crash.thumbarium"), source = mDir.filePath("crash");
	QVERIFY(pictures(source, 3));
	{
		MainWin win;
		show(win);
		QVERIFY(create(win, file));
	}
	ScanOrder order = orderFor(source, "Eins");
	{
		ScanQueue queue;
		queue.open(file, false);
		order.token = "entered";
		queue.add(order);
		order.name	= "Zwei";		// this one is not in the catalog, its name is taken
		order.token = "other";
		queue.add(order);
	}
	{
		DataBase db;
		db.setFile(file);
		QVERIFY(db.init() && db.open());
		QSqlQuery query = db.newQuery();
		QVERIFY(query.exec(QString("INSERT INTO Folder (name, type, token) VALUES ('Eins', %1, 'entered'), ('Zwei', %1, 'foreign')").arg(static_cast<int>(FolderRecord::FR_FOLDER))));
		QVERIFY(query.exec("SELECT id FROM Folder WHERE token = 'entered'") && query.next());
		order.volume.folder = query.value(0).toLongLong();
		query.finish();
		QVERIFY(order.volume.save(&db));
	}
	MainWin win;
	show(win);
	QVERIFY(open(win, file));
	QVERIFY(win.queue()->orders().at(0).medium != 0);
	QCOMPARE(win.queue()->orders().at(1).medium, 0);
	win.showJobs();
	win.findChild<JobsWin *>()->findChild<QPushButton *>("continueAll")->click();
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Done, 20000);
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(1).state, ScanOrder::Failed, 20000);

	DataBase db;
	db.setFile(file);
	QVERIFY(db.init() && db.open());
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("SELECT count(*), sum(status <> 0), (SELECT count(*) FROM Folder) FROM Entry") && query.next());
	QCOMPARE(query.value(0).toInt(), 3);
	QCOMPARE(query.value(1).toInt(), 0);
	QCOMPARE(query.value(2).toInt(), 2);
	win.findChild<JobsWin *>()->findChild<QPushButton *>("clear")->click();
}

void TestUi::failedIsRemembered()
{
	const QString file = mDir.filePath("failed.thumbarium"), source = mDir.filePath("failed");
	QVERIFY(pictures(source, 1));
	{
		MainWin win;
		show(win);
		QVERIFY(create(win, file));
		win.showJobs();
		win.enqueue(orderFor(source, "Eins"));
		QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Done, 20000);
		win.enqueue(orderFor(source, "Eins"));		// the name is taken
		QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(1).state, ScanOrder::Failed, 20000);
		win.close();
	}
	{
		MainWin win;
		show(win);
		QVERIFY(open(win, file));
		QCOMPARE(win.queue()->orders().size(), 1);
		win.showJobs();
		QTRY_VERIFY(win.findChild<JobBar *>()->isVisible());
		win.findChild<JobsWin *>()->findChild<QPushButton *>("continueAll")->click();
		QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Failed, 20000);
		win.findChild<JobsWin *>()->findChild<QPushButton *>("clear")->click();
	}
	MainWin win;
	show(win);
	QVERIFY(open(win, file));
	QVERIFY(win.queue()->orders().isEmpty());
}

void TestUi::closeAndStart()
{
	const QString one = mDir.filePath("start1.thumbarium"), two = mDir.filePath("start2.thumbarium");
	const auto	  isOpen = [](const MainWin &win, const QString &name) { return win.windowTitle().startsWith(name); };
	{
		MainWin win;
		show(win);
		QAction *close = win.findChild<QAction *>("closeCatalog");
		QVERIFY(!close->isEnabled());
		QVERIFY(fill("start1.thumbarium", 5, 2) && open(win, one));
		QVERIFY(findAll(win));
		QVERIFY(win.entries()->rowCount() > 0);
		QVERIFY(close->isEnabled());
		close->trigger();
		QCOMPARE(win.windowTitle(), QString("Thumbarium"));
		QCOMPARE(win.entries()->rowCount(), 0);
		QVERIFY(!close->isEnabled() && !win.isLoading());
		QVERIFY(QFile::rename(one, one + ".x") && QFile::rename(one + ".x", one));		// nothing holds the file
		// the window works without one, and with the next
		win.findChild<QLineEdit *>("search")->setText("Bild");
		win.findChild<QTreeView *>()->setCurrentIndex(win.findChild<QTreeView *>()->model()->index(0, 0));
		QTest::qWait(500);
		QCOMPARE(win.entries()->rowCount(), 0);
		shot(&win, "15-closed");
		QVERIFY(create(win, two));
		QVERIFY(ready(win) && isOpen(win, "start2"));
	}

	const auto starts = [&](int start, const QString &given = QString()) {
		AppSettings().setValue("start", start);
		MainWin win;
		show(win);
		win.openFirst(given);
		ready(win);
		return win.windowTitle();
	};
	AppSettings().setValue("startCatalog", one);
	AppSettings().setValue("lastCatalog", two);
	QVERIFY(starts(MainWin::LastCatalog).startsWith("start2"));
	QCOMPARE(starts(MainWin::NoCatalog), QString("Thumbarium"));
	QVERIFY(starts(MainWin::NoCatalog, two).startsWith("start2"));		// given on the command line
	QVERIFY(starts(MainWin::FixedCatalog).startsWith("start1"));
	{
		MainWin		win;
		const QMenu *menu = win.findChild<QMenu *>("start");
		QCOMPARE(menu->actions().size(), 3);
		QVERIFY(menu->actions().at(1)->isChecked() && menu->actions().at(1)->text().contains("start1"));
		menu->actions().at(2)->trigger();
		QCOMPARE(AppSettings().value("start").toInt(), static_cast<int>(MainWin::NoCatalog));
	}
	AppSettings().setValue("startCatalog", mDir.filePath("gone.thumbarium"));
	bool   told = false;
	QTimer closer;
	connect(&closer, &QTimer::timeout, qApp, [&told] {
		if(QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
			told = true;
			box->close();
		}
	});
	closer.start(50);
	QCOMPARE(starts(MainWin::FixedCatalog), QString("Thumbarium"));
	QVERIFY(told);
	AppSettings().remove("start");
	AppSettings().remove("startCatalog");
}

// Pictures are removed from the strip after one question, which can be turned off
void TestUi::removePictures()
{
	const QString file = mDir.filePath("remove.thumbarium");
	QDir		  source(mDir.filePath("remove"));
	QVERIFY(source.mkpath("."));
	QVERIFY(TestFiles::write(source.filePath("a.avi"), TestFiles::avi(320, 240, 500, 24)));
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	bool done = false;
	QVERIFY(win.startJob(new ScanJob(file, source.path(), "CD", FolderRecord::FR_HDD), [&done] { done = true; }));
	QTRY_VERIFY_WITH_TIMEOUT(done, 30000);
	QVERIFY(ready(win));
	QVERIFY(findAll(win));
	win.findChild<QListView *>("files")->setCurrentIndex(win.entries()->index(0));
	PreviewView *view  = win.findChild<DetailPanel *>()->preview();
	QListWidget *strip = view->findChild<QListWidget *>();
	QTRY_VERIFY(strip->count() >= 8);
	const int count = strip->count();

	int		   asked  = 0;
	bool	   accept = false, never = false;
	QTimer	   clicker;
	connect(&clicker, &QTimer::timeout, qApp, [&] {
		QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
		if(box == nullptr) return;
		asked++;
		if(never && (box->checkBox() != nullptr)) box->checkBox()->setChecked(true);
		for(QAbstractButton *button : box->buttons()) {
			if((box->buttonRole(button) == QMessageBox::AcceptRole) != accept) continue;
			button->click();
			return;
		}
	});
	clicker.start(50);
	const auto remove = [strip, view] {
		strip->clearSelection();
		strip->setCurrentRow(1);
		view->removeAction()->trigger();
	};
	AppSettings().remove("askRemovePictures");
	remove();
	QCOMPARE(asked, 1);
	QTest::qWait(500);
	QCOMPARE(strip->count(), count);
	accept = never = true;
	remove();
	QCOMPARE(asked, 2);
	QTRY_COMPARE(strip->count(), count - 1);
	remove();
	QTRY_COMPARE(strip->count(), count - 2);
	// with the key that is there for it
#ifdef Q_OS_MACOS
	QVERIFY(view->removeAction()->shortcuts().contains(QKeySequence(Qt::Key_Backspace)));
#endif
	QVERIFY(view->removeAction()->shortcuts().contains(QKeySequence(Qt::Key_Delete)));
	QCOMPARE(asked, 2);
	AppSettings().remove("askRemovePictures");
}

// What was entered or chosen is not thrown away by one key
void TestUi::discardQuestions()
{
	MediaPreview frame;
	frame.jpeg	 = TestFiles::encoded(TestFiles::picture(40, 30), "JPG");
	FramesWin dialog("film.mp4", MediaSettings(), [] { return QString(); }, [](const QList<qint64> &, const QList<qint64> &, const QList<MediaPreview> &, const FramesWin::DoneFunction &) {});
	QList<MediaPreview> frames;
	for(int i = 0; i < 3; i++) {
		frame.timeMs = 1000 * i;
		frames << frame;
	}
	dialog.setFrames(frames);
	dialog.setAttribute(Qt::WA_DontShowOnScreen);
	dialog.show();
	dialog.reject();		// nothing changed, no question
	QVERIFY(!dialog.isVisible());

	dialog.show();
	const QList<QListWidget *> lists = dialog.findChildren<QListWidget *>();
	for(QListWidget *list : lists) if(list->count() == 3) list->item(1)->setCheckState(Qt::Unchecked);
	answer(300, QMessageBox::Cancel);
	dialog.reject();
	QVERIFY(dialog.isVisible());
	QTimer::singleShot(300, qApp, [] {
		QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
		if(box == nullptr) return;
		for(QAbstractButton *button : box->buttons()) if(box->buttonRole(button) == QMessageBox::DestructiveRole) button->click();
	});
	dialog.reject();
	QVERIFY(!dialog.isVisible());
}

void TestUi::refreshQuestion()
{
	const QString file = mDir.filePath("refresh.thumbarium");
	QDir		  source(mDir.filePath("auffrischen"));
	QVERIFY(source.mkpath("."));
	for(int i = 0; i < 3; i++) QVERIFY(TestFiles::write(source.filePath(QString("%1.jpg").arg(i)), TestFiles::encoded(TestFiles::picture(400, 300, i), "JPG")));

	MainWin *win = new MainWin;
	show(*win);
	QVERIFY(create(*win, file));
	bool done = false;
	QVERIFY(win->startJob(new ScanJob(file, source.path(), "A", FolderRecord::FR_FOLDER), [&done] { done = true; }));
	QTRY_VERIFY(done);
	QVERIFY(ready(*win));
	QTreeView *tree = win->findChild<QTreeView *>();
	tree->setCurrentIndex(tree->model()->index(0, 0, tree->model()->index(0, 0)));
	QTRY_COMPARE(win->entries()->rowCount(), 3);

	QVERIFY(QFile::remove(source.filePath("1.jpg")));
	QTimer clicker;
	connect(&clicker, &QTimer::timeout, qApp, [] {
		QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
		if(box == nullptr) return;
		for(QAbstractButton *button : box->buttons()) {
			if(box->buttonRole(button) == QMessageBox::DestructiveRole) button->click();
		}
	});
	clicker.start(50);
	QVERIFY(QMetaObject::invokeMethod(win, "refreshMedium"));
	QTRY_COMPARE(win->entries()->rowCount(), 2);
	clicker.stop();
	QTRY_VERIFY(!win->findChild<JobBar *>()->isRunning());

	// deleted while the job waits for the answer
	QVERIFY(QFile::remove(source.filePath("2.jpg")));
	QVERIFY(QMetaObject::invokeMethod(win, "refreshMedium"));
	QThread::msleep(500);
	delete win;
}

// "Choose folder" is about the medium that was refreshed, not the one selected meanwhile
void TestUi::otherSelection()
{
	const QString file = mDir.filePath("other.thumbarium");
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	for(const QString &name : {QString("A"), QString("B")}) {
		const QDir source(mDir.filePath("other" + name));
		QVERIFY(source.mkpath("."));
		for(int i = 0; i < 3; i++) QVERIFY(TestFiles::write(source.filePath(QString("%1.jpg").arg(i)), TestFiles::encoded(TestFiles::picture(400, 300, i), "JPG")));
		bool done = false;
		QVERIFY(win.startJob(new ScanJob(file, source.path(), name, FolderRecord::FR_FOLDER), [&done] { done = true; }));
		QTRY_VERIFY(done);
		QVERIFY(ready(win));
	}
	for(int i = 0; i < 3; i++) QVERIFY(TestFiles::write(mDir.filePath(QString("otherA/%1.jpg").arg(i)), TestFiles::encoded(TestFiles::picture(900 + i, 300, i), "JPG")));
	QTreeView *tree = win.findChild<QTreeView *>();
	const auto pick = [&](int row) { tree->setCurrentIndex(tree->model()->index(row, 0, tree->model()->index(0, 0))); };
	pick(0);

	QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
	QString asked, chosen;
	QTimer	user;
	connect(&user, &QTimer::timeout, &win, [&] {
		QWidget *top = QApplication::activeModalWidget();
		if(QFileDialog *dialog = qobject_cast<QFileDialog *>(top)) {
			chosen = dialog->windowTitle();
			dialog->reject();
		} else if(QMessageBox *box = qobject_cast<QMessageBox *>(top)) {
			asked = box->text();
			pick(1);
			const QList<QAbstractButton *> buttons = box->buttons();
			for(QAbstractButton *button : buttons) if(box->buttonRole(button) == QMessageBox::ActionRole) button->click();
		}
	});
	user.start(50);
	QVERIFY(QMetaObject::invokeMethod(&win, "refreshMedium"));
	QTRY_VERIFY(!chosen.isEmpty());
	QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false);
	QVERIFY2(asked.contains("A\"") || asked.contains(QString::fromUtf8("A\xe2\x80\x9c")), qPrintable(asked));
	QVERIFY2(chosen.contains("A\"") || chosen.contains(QString::fromUtf8("A\xe2\x80\x9c")), qPrintable(chosen));
}

void TestUi::placeIsKept()
{
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));
	QTreeView *tree = win.findChild<QTreeView *>();
	QListView *list = win.findChild<QListView *>("files");
	tree->expandAll();
	tree->setCurrentIndex(tree->model()->index(0, 0, tree->model()->index(0, 0, tree->model()->index(0, 0))));
	QTRY_COMPARE(win.entries()->rowCount(), 500);
	list->setCurrentIndex(win.entries()->index(400));
	list->scrollTo(win.entries()->index(400));
	const DataBase::Id id	 = win.entries()->item(400).id;
	const int		   place = list->verticalScrollBar()->value();
	QVERIFY(place > 0);

	bool done = false;
	QVERIFY(win.startJob(new CompactJob(mDir.filePath("place.thumbarium")), [&done] { done = true; }));
	QTRY_VERIFY(done);
	QVERIFY(ready(win));
	QVERIFY(list->currentIndex().isValid());
	QCOMPARE(win.entries()->item(list->currentIndex().row()).id, id);
	QCOMPARE(list->verticalScrollBar()->value(), place);

	win.findChild<QLineEdit *>("search")->setText("Bild 4");
	QTRY_COMPARE(win.entries()->rowCount(), 111);
	QCOMPARE(win.entries()->item(list->currentIndex().row()).id, id);
}

void TestUi::compactReport()
{
	const QString file = mDir.filePath("compact.thumbarium");
	QVERIFY(QFile::copy(mDir.filePath("place.thumbarium"), file));
	{
		DataBase db;
		QVERIFY(db.init());
		db.setFile(file);
		QVERIFY(db.open());
		QVERIFY(db.newQuery().exec("CREATE TABLE Waste AS SELECT zeroblob(3000000) AS data"));
		QVERIFY(db.newQuery().exec("DROP TABLE Waste"));
	}
	const qint64 before = QFileInfo(file).size();
	MainWin win;
	show(win);
	QVERIFY(open(win, file));

	QString text, more;
	const auto compact = [&] {
		text.clear();
		QTimer look;
		connect(&look, &QTimer::timeout, &win, [&] {
			QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
			if((box == nullptr) || (box->objectName() != "compacted")) return;
			text = box->text();
			more = box->informativeText();
			box->button(QMessageBox::Close)->click();
		});
		look.start(20);
		return QMetaObject::invokeMethod(&win, "compactCatalog") && QTest::qWaitFor([&] { return !text.isEmpty(); }, 20000) && ready(win);
	};
	const auto size = [](qint64 bytes) { return QLocale().formattedDataSize(bytes, 2); };

	QVERIFY(compact());
	const qint64 after = QFileInfo(file).size();
	QVERIFY(before - after > 2900000);
	QVERIFY2(text.contains(size(before - after)), qPrintable(text));
	QVERIFY2(more.contains(size(before)) && more.contains(size(after)), qPrintable(more));

	// nothing is left to do, and it says so
	const QString first = text;
	QVERIFY(compact());
	QCOMPARE(QFileInfo(file).size(), after);
	QVERIFY(text != first);
	QVERIFY2(!text.contains(size(0)) && more.contains(size(after)), qPrintable(text + more));
}

void TestUi::previewFollowsFile()
{
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));
	DataBase db;
	QVERIFY(db.init());
	db.setFile(mDir.filePath("place.thumbarium"));
	QVERIFY(db.open());
	QVERIFY(findAll(win));

	CatalogReader	   reader(db.file());
	PreviewWin		   preview(&reader, win.entries(), 300);
	const DataBase::Id id = preview.entry();
	win.entries()->setSorting(EntryModel::SortName, Qt::DescendingOrder);
	QCOMPARE(preview.entry(), id);
	QVERIFY(preview.windowTitle().contains(QString("(%1").arg(win.entries()->rowOf(id) + 1)));
}

void TestUi::longNames()
{
	MainWin win;
	show(win);
	const int empty = win.minimumSizeHint().width();
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));
	QVERIFY(findAll(win));
	const int width = win.width(), minimum = win.minimumSizeHint().width();

	EntryModel::Item item = win.entries()->item(0);
	item.name = QString("Ein_sehr").repeated(20) + QString("x").repeated(100) + "<b>.jpg";
	DataBase db;
	QVERIFY(db.init());
	db.setFile(mDir.filePath("place.thumbarium"));
	QVERIFY(db.open());
	CatalogReader reader(db.file());
	win.findChild<DetailPanel *>()->showEntry(&reader, item, FolderTree());
	QTest::qWait(100);
	shot(&win, "8-long");
	QCOMPARE(minimum, empty);		// the file types of the catalog do not need more room
	QCOMPARE(win.width(), width);
	QCOMPARE(win.minimumSizeHint().width(), minimum);
}

void TestUi::smallThumbs()
{
	{
		MainWin win;
		show(win);
		win.findChild<QSlider *>()->setValue(64);
		win.close();
	}
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));
	QVERIFY(findAll(win));
	QListView *list = win.findChild<QListView *>("files");
	QTRY_VERIFY(list->visualRect(win.entries()->index(0)).width() > 0);
	QVERIFY(list->visualRect(win.entries()->index(0)).width() < 100);
	win.findChild<QSlider *>()->setValue(160);
	win.close();
}

void TestUi::removeIsFast()
{
	const QString file = mDir.filePath("remove.thumbarium");
	QVERIFY(fill("remove.thumbarium", 10000));
	DataBase db;
	QVERIFY(db.init());
	db.setFile(file);
	QVERIFY(db.open());
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("INSERT INTO Preview (entry, kind, position, image) SELECT id, 0, 0, randomblob(5000) FROM Entry"));
	const qint64 before = QFileInfo(file).size();

	QElapsedTimer timer;
	timer.start();
	RemoveJob job(file, 1, QString(), "CD");
	job.start();
	QVERIFY(job.wait(60000));
	qInfo() << "10000 files removed in" << timer.elapsed() << "ms";
	QCOMPARE(job.result(), Job::Succeeded);
	QVERIFY(QFileInfo(file).size() < before / 20);
	QVERIFY(timer.elapsed() < 15000);
	QVERIFY(query.exec("PRAGMA integrity_check") && query.next());
	QCOMPARE(query.value(0).toString(), QString("ok"));
}

// A few at first, more on demand
void TestUi::moreFiles()
{
	MainWin win;
	show(win);
	win.entries()->setLimit(200);
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));
	QVERIFY(findAll(win));
	QCOMPARE(win.entries()->fileCount(), 200);
	QVERIFY(win.entries()->hasMore());
	QVERIFY(!win.findChild<QLabel *>("info")->isHidden());
	QSet<DataBase::Id> files;
	for(int expected : {400, 500}) {
		emit win.findChild<QLabel *>("info")->linkActivated("more");
		QVERIFY(ready(win));
		QCOMPARE(win.entries()->fileCount(), expected);
	}
	QVERIFY(!win.entries()->hasMore());
	for(int row = 0; row < 500; row++) files << win.entries()->item(row).id;
	QCOMPARE(files.size(), 500);
}

// New files are found without searching again
void TestUi::searchWhileReading()
{
	const QString file = mDir.filePath("live.thumbarium");
	QDir		  source(mDir.filePath("live"));
	QVERIFY(source.mkpath("tief/unten"));
	const QByteArray jpeg = TestFiles::encoded(TestFiles::picture(1500, 1000), "JPG");
	for(int i = 0; i < 600; i++) QVERIFY(TestFiles::write(source.filePath(QString("tief/unten/Bild %1.jpg").arg(i)), jpeg));		// fast computers were through with 200 before anybody looked

	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	win.findChild<QLineEdit *>("search")->setText("Bild 7");
	QTRY_VERIFY(win.entries()->isSearch() && !win.isLoading());
	QCOMPARE(win.entries()->rowCount(), 0);
	bool done = false;
	QVERIFY(win.startJob(new ScanJob(file, source.path(), "Live", FolderRecord::FR_HDD), [&done] { done = true; }));
	QTRY_VERIFY(win.entries()->rowCount() > 0);
	QVERIFY(!done);
	QTRY_VERIFY_WITH_TIMEOUT(done, 60000);
	QVERIFY(ready(win));
	QCOMPARE(win.entries()->rowCount(), 11);		// 7, 70 to 79
	QTRY_COMPARE(win.findChild<QTreeView *>()->model()->index(0, 0).data(FolderModel::HitsRole).toInt(), 11);
	for(int row = 0; row < 11; row++) {
		QCOMPARE(win.entries()->item(row).status, EntryRecord::ES_OK);
		QCOMPARE(win.entries()->index(row).data(EntryModel::PathRole).toString(), QString("Live / tief / unten"));
	}
	QTRY_VERIFY(!win.entries()->index(0).data(Qt::DecorationRole).value<QPixmap>().isNull());
}

// The window tells it and goes on by itself
void TestUi::catalogGoesAway()
{
	QVERIFY(fill("away.thumbarium", 20));
	const QString file = mDir.filePath("away.thumbarium");
	MainWin		  win;
	show(win);
	QVERIFY(open(win, file));
	QTest::qWait(300);

	// what a broken network connection looks like: no connection to it works
	QFile locked(file);
	QVERIFY(locked.open(QIODevice::ReadWrite));
	const QByteArray start = locked.read(100);
	QVERIFY(locked.seek(0) && (locked.write(QByteArray(100, 'x')) == 100) && locked.flush());
	win.findChild<QLineEdit *>("search")->setText("Bild");
	QLabel *info = win.findChild<QLabel *>("info");
	QTRY_VERIFY_WITH_TIMEOUT(!info->isHidden() && !info->text().contains('%') && !win.entries()->isBusy() && win.entries()->isSearch(), 15000);
	QCOMPARE(win.entries()->rowCount(), 0);
	QVERIFY(locked.seek(0) && (locked.write(start) == 100) && locked.flush());
	locked.close();
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->rowCount(), 20, 20000);
	QTRY_VERIFY(info->isHidden());
}

namespace {
// as if a scan was running, without changing anything
class Idle final : public Job
{
	public:
		~Idle() override { stop(); }
		QString title() const override { return "Idle"; }

	protected:
		Result work() override
		{
			while(!isCancelled()) msleep(10);
			return Succeeded;
		}
};
}

// Far down in a long list, also with hits that come later: nothing moves
void TestUi::placeFarDown()
{
	QVERIFY(fill("far.thumbarium", 4000));
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("far.thumbarium")));
	QVERIFY(findAll(win));
	QListView *list = win.findChild<QListView *>("files");
	const auto top = [&] {
		const QModelIndex index = list->indexAt(QPoint(60, 60));
		return index.isValid() ? win.entries()->item(index.row()).id : 0;
	};
	list->setCurrentIndex(win.entries()->index(5));
	QTRY_VERIFY(list->visualRect(win.entries()->index(3500)).isValid());
	list->scrollTo(win.entries()->index(3000), QAbstractItemView::PositionAtTop);
	const DataBase::Id before = top();
	QVERIFY(before != 0);

	DataBase db;
	db.setFile(mDir.filePath("far.thumbarium"));
	QVERIFY(db.init() && db.open());
	QSqlQuery query = db.newQuery();
	QVERIFY(query.exec("INSERT INTO Entry (filename, folder, generictype, filesize, mtime, status) SELECT 'A new ' || filename, folder, 1, 1, 1, 0 FROM Entry LIMIT 5"));
	win.entries()->loadNew();
	QVERIFY(ready(win));
	QCOMPARE(win.entries()->fileCount(), 4005);
	QTest::qWait(100);
	QCOMPARE(top(), before);

	// the end of a job reads everything again, but the order stays as well
	QVERIFY(win.startJob(new Idle));
	win.findChild<JobBar *>()->cancelJob();
	QTRY_VERIFY(!win.isLoading());
	QTest::qWait(200);
	QCOMPARE(top(), before);
	QCOMPARE(win.entries()->item(4000).name.left(5), "A new");
}

// The catalog is away in the middle of a search: later it goes on, not from the end
void TestUi::outageInSearch()
{
	QVERIFY(fill("gap.thumbarium", 60000));
	const QString file = mDir.filePath("gap.thumbarium");
	MainWin		  win;
	show(win);
	win.entries()->setLimit(1000000);
	QVERIFY(open(win, file));
	QVERIFY(win.startJob(new Idle));

	QFile raw(file);
	QVERIFY(raw.open(QIODevice::ReadWrite));
	const QByteArray start = raw.read(100);
	win.findChild<QLineEdit *>("search")->setText("Bild");
	QTRY_VERIFY(win.entries()->isSearch() && win.entries()->isBusy());
	QVERIFY(raw.seek(0) && (raw.write(QByteArray(100, 'x')) == 100) && raw.flush());
	QTRY_VERIFY_WITH_TIMEOUT(!win.entries()->isBusy(), 20000);
	QVERIFY(raw.seek(0) && (raw.write(start) == 100) && raw.flush());
	raw.close();
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->fileCount(), 60000, 30000);
	QSet<DataBase::Id> files;
	for(int row = 0; row < win.entries()->rowCount(); row++) files << win.entries()->item(row).id;
	QCOMPARE(files.size(), 60000);
	win.findChild<JobBar *>()->cancelJob();
	QVERIFY(ready(win));
}

// Whatever reloads or sorts the list: exactly the same files, or the wrong ones are deleted
void TestUi::selectionStays()
{
	MainWin win;
	show(win);
	QVERIFY(open(win, mDir.filePath("place.thumbarium")));
	QVERIFY(findAll(win));
	QListView *list = win.findChild<QListView *>("files");
	QComboBox *sort = win.findChild<QComboBox *>("sort");
	const auto names = [&] {
		QStringList			  result;
		const QModelIndexList selected = list->selectionModel()->selectedIndexes();
		for(const QModelIndex &index : selected) result << win.entries()->item(index.row()).name;
		result.sort();
		return result;
	};
	const auto click = [&](int row, Qt::KeyboardModifiers keys) { QTest::mouseClick(list->viewport(), Qt::LeftButton, keys, list->visualRect(win.entries()->index(row)).center()); };
	const auto check = [&] {
		const QStringList before  = names();
		const QString	  current = win.entries()->item(list->currentIndex().row()).name;
		for(const int key : {EntryModel::SortSize, EntryModel::SortName}) {
			sort->setCurrentIndex(key);
			if((names() != before) || (win.entries()->item(list->currentIndex().row()).name != current)) return false;
		}
		return true;
	};

	click(0, Qt::NoModifier);
	QVERIFY(check());
	click(1, Qt::ControlModifier);
	click(2, Qt::ControlModifier);
	QCOMPARE(names().size(), 3);
	QVERIFY(check());
	click(2, Qt::ControlModifier);		// the current one is not selected any more
	QCOMPARE(names().size(), 2);
	QVERIFY(check());
	click(0, Qt::NoModifier);
	click(3, Qt::ControlModifier);
	click(3, Qt::ControlModifier);
	QCOMPARE(names().size(), 1);
	QVERIFY(check());
	click(0, Qt::NoModifier);
	click(0, Qt::ControlModifier);
	QCOMPARE(names(), QStringList());
	QVERIFY(check());
	list->selectAll();
	click(4, Qt::ControlModifier);
	QCOMPARE(names().size(), 499);
	QVERIFY(check());
}

static QStringList selectedNames(const MainWin &win)
{
	QStringList			  result;
	const QModelIndexList selected = win.findChild<QListView *>("files")->selectionModel()->selectedIndexes();
	for(const QModelIndex &index : selected) result << win.entries()->item(index.row()).name;
	result.sort();
	return result;
}

// The number of a removed file is given to the next one, but not that it was selected
void TestUi::selectionOfRemoved()
{
	const QString file = mDir.filePath("reused.thumbarium");
	QVERIFY(fill("reused.thumbarium", 20));
	MainWin win;
	show(win);
	QVERIFY(open(win, file));
	QVERIFY(findAll(win));
	QListView  *list   = win.findChild<QListView *>("files");
	const auto	select = [&](const QList<DataBase::Id> &files) {		// the last one is the current one
		list->clearSelection();
		for(const DataBase::Id id : files) list->selectionModel()->setCurrentIndex(win.entries()->index(win.entries()->rowOf(id)), QItemSelectionModel::Select);
	};
	const auto replace = [&](const QString &name) {
		DataBase db;
		db.setFile(file);
		if(!db.init() || !db.open()) return false;
		QSqlQuery query = db.newQuery();
		return query.exec("DELETE FROM Entry WHERE id = 20") && query.exec("INSERT INTO Entry (filename, folder, generictype, filesize, mtime) SELECT '" + name + "', folder, 1, length('" + name + "') * 100, 99 FROM Entry WHERE id = 1") && (query.lastInsertId().toInt() == 20);
	};
	const auto reload = [&] {
		win.findChild<QLineEdit *>("search")->setText((win.findChild<QLineEdit *>("search")->text() == ".jpg") ? "jpg" : ".jpg");
		return QTest::qWaitFor([&] { return win.entries()->isBusy(); }, 2000) && ready(win);
	};
	select({3, 20});
	QVERIFY(replace("Neu.jpg") && reload());
	QVERIFY(win.entries()->rowOf(20) >= 0);
	QCOMPARE(selectedNames(win), QStringList("Bild 3.jpg"));
	select({20, 3});
	QVERIFY(replace("Neuer.jpg") && reload());
	QCOMPARE(selectedNames(win), QStringList("Bild 3.jpg"));

	// without a current one, or when it is not in the list any more
	list->selectionModel()->clear();
	list->selectionModel()->select(QItemSelection(win.entries()->index(0), win.entries()->index(2)), QItemSelectionModel::Select);
	const QStringList before = selectedNames(win);
	win.findChild<QComboBox *>("sort")->setCurrentIndex(EntryModel::SortSize);
	QCOMPARE(selectedNames(win), before);
	win.findChild<QComboBox *>("sort")->setCurrentIndex(EntryModel::SortName);
	select({10, 11, 12, 1});
	win.findChild<QLineEdit *>("search")->setText("Bild 11");
	QTRY_VERIFY(!win.isLoading() && (win.entries()->fileCount() == 1));
	QCOMPARE(selectedNames(win), QStringList("Bild 11.jpg"));
}

void TestUi::selectionInBatches()
{
	QVERIFY(fill("batches.thumbarium", 200000));
	MainWin win;
	show(win);
	win.entries()->setLimit(1000000);
	QVERIFY(open(win, mDir.filePath("batches.thumbarium")));
	QLineEdit *search = win.findChild<QLineEdit *>("search");
	QListView *list	  = win.findChild<QListView *>("files");
	const auto find	  = [&](const QString &text) {
		search->setText(text);
		return QTest::qWaitFor([&] { return win.entries()->isBusy(); }, 5000) && QTest::qWaitFor([&] { return !win.isLoading() && (win.entries()->fileCount() == 200000); }, 60000);
	};
	QVERIFY(find("Bild"));
	list->setCurrentIndex(win.entries()->index(win.entries()->rowOf(5)));
	list->selectionModel()->select(win.entries()->index(win.entries()->rowOf(199995)), QItemSelectionModel::Select);
	QVERIFY(find("Bil"));
	QCOMPARE(selectedNames(win), (QStringList{"Bild 199995.jpg", "Bild 5.jpg"}));
}

// Some expressions would take minutes for a single name
void TestUi::complexPattern()
{
	const QString file = mDir.filePath("complex.thumbarium");
	{
		DataBase db;
		db.setFile(file);
		QVERIFY(db.init() && db.create() && TestFiles::selectTypes(db) && db.beginTransaction());
		const DataBase::Id folder = db.resolveFolderPath("CD", "A", FolderRecord::FR_CD, true);
		QSqlQuery query = db.newQuery();
		query.prepare("WITH RECURSIVE n (i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 3000) INSERT INTO Entry (filename, folder, generictype, filesize, mtime) SELECT 'Holiday_pictures_of_the_family_' || i || '.jpg', ?, 1, i, i FROM n");
		query.addBindValue(folder);
		QVERIFY(query.exec() && db.commit());
	}
	MainWin win;
	show(win);
	QVERIFY(open(win, file));
	win.findChild<QAction *>("regex")->setChecked(true);
	QElapsedTimer timer;
	timer.start();
	win.findChild<QLineEdit *>("search")->setText("^(\\w+\\s?)*$");
	QTRY_VERIFY_WITH_TIMEOUT(win.entries()->isTooComplex(), 5000);
	QTRY_VERIFY_WITH_TIMEOUT(!win.entries()->isBusy() && !win.entries()->isCounting(), 5000);
	QVERIFY(win.entries()->hits().isEmpty());
	QVERIFY(timer.elapsed() < 8000);
	win.findChild<QLineEdit *>("search")->setText("family_12.\\.jpg$");
	QTRY_COMPARE_WITH_TIMEOUT(win.entries()->fileCount(), 10, 5000);
	QVERIFY(!win.entries()->isTooComplex());
	win.findChild<QAction *>("regex")->setChecked(false);
}

void TestUi::copiedName()
{
	DetailPanel		 panel;
	EntryModel::Item item;
	item.id	  = 1;
	item.name = "IMG_2019-07-01.jpg";
	item.type = FileType::GT_IMAGE;
	panel.setAttribute(Qt::WA_DontShowOnScreen);
	panel.show();
	panel.showEntry(nullptr, item, FolderTree());
	const QString before = QGuiApplication::clipboard()->text();
	QLabel		 *name	 = nullptr;
	for(QLabel *label : panel.findChildren<QLabel *>()) if(label->text().contains("IMG")) name = label;
	QVERIFY(name != nullptr);
	name->setFocus();
	name->setSelection(0, static_cast<int>(name->text().size()));
	QTest::keySequence(name, QKeySequence::Copy);
	QTRY_COMPARE(QGuiApplication::clipboard()->text(), item.name);
	const QString foreign = QString::fromUtf8("\xf0\x9f\x98\x80") + QChar(0x200b);		// of another program
	QGuiApplication::clipboard()->setText(foreign);
	QTest::qWait(50);
	QCOMPARE(QGuiApplication::clipboard()->text(), foreign);
	QGuiApplication::clipboard()->setText(before);
}

// The list of jobs follows a new name, and does what was asked for last
void TestUi::renamedOrder()
{
	const QString file = mDir.filePath("renamed.thumbarium"), source = mDir.filePath("renamed");
	QVERIFY(pictures(source, 2));
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	bool done = false;
	QVERIFY(win.startJob(new ScanJob(file, source, "Alt", FolderRecord::FR_HDD), [&done] { done = true; }));
	QTRY_VERIFY_WITH_TIMEOUT(done, 30000);
	QVERIFY(ready(win));
	QTreeView *tree = win.findChild<QTreeView *>();
	tree->setCurrentIndex(tree->model()->index(0, 0, tree->model()->index(0, 0)));
	ScanOrder order = orderFor(source, "Alt");
	order.medium	= tree->currentIndex().data(FolderModel::IdRole).toLongLong();
	order.state		= ScanOrder::Paused;
	ScanQueue *queue = const_cast<ScanQueue *>(win.queue());
	queue->add(order);
	ScanOrder other = orderFor(source, "Neu");
	other.state		= ScanOrder::Paused;
	const quint64 second = queue->add(other);

	const auto rename = [](const QString &name) {
		QTimer::singleShot(400, qApp, [name] {
			MediumWin *dialog = qobject_cast<MediumWin *>(QApplication::activeModalWidget());
			if(dialog == nullptr) return;
			dialog->findChildren<QLineEdit *>().at(0)->setText(name);
			answer(300, QMessageBox::Ok);		// if the name is taken
			dialog->accept();
			if(dialog->isVisible()) dialog->reject();
		});
	};
	rename("Neu");		// another one that is still to be read is called so
	QVERIFY(QMetaObject::invokeMethod(&win, "editMedium"));
	QCOMPARE(queue->orders().at(0).name, QString("Alt"));
	queue->remove(second);
	rename("Neu");
	QVERIFY(QMetaObject::invokeMethod(&win, "editMedium"));
	QCOMPARE(queue->orders().at(0).name, QString("Neu"));
}

// A folder from the tree, files from the list, and what the list of jobs makes of it
void TestUi::refreshPart()
{
	QDir source(mDir.filePath("part"));
	QVERIFY(source.mkpath("A") && source.mkpath("B"));
	const auto photo = [&source](const QString &name, int number) { return TestFiles::write(source.filePath(name), TestFiles::encoded(TestFiles::picture(400, 300, number), "JPG")); };
	QVERIFY(photo("A/a.jpg", 1) && photo("A/b.jpg", 2) && photo("B/c.jpg", 3));
	const QString file = mDir.filePath("part.thumbarium");
	MainWin win;
	show(win);
	QVERIFY(create(win, file));
	win.enqueue(orderFor(source.path(), "Part"));
	QTRY_COMPARE_WITH_TIMEOUT(win.queue()->orders().at(0).state, ScanOrder::Done, 30000);
	const auto number = [&file](const QString &sql) {
		DataBase db;
		db.setFile(file);
		if(!db.init() || !db.open()) return -1;
		QSqlQuery query = db.newQuery();
		return query.exec(sql) ? (query.next() ? query.value(0).toInt() : 0) : -1;
	};
	QAction	  *folder	= win.findChild<QAction *>("refreshFolder"), *selected = win.findChild<QAction *>("refreshSelected"), *whole = win.findChild<QAction *>("refresh");
	QTreeView *tree		= win.findChild<QTreeView *>();
	QVERIFY((folder != nullptr) && (selected != nullptr) && (whole != nullptr) && (tree != nullptr));
	QTRY_VERIFY(whole->isEnabled() || (tree->model()->rowCount(tree->model()->index(0, 0)) == 1));
	const auto done = [&win](int orders) { return QTest::qWaitFor([&win, orders] { return (win.queue()->orders().size() == orders) && (win.queue()->orders().constLast().state == ScanOrder::Done) && !win.isLoading(); }, 30000); };
	const auto at = [tree](const QString &name) {
		const QModelIndex medium = tree->model()->index(0, 0, tree->model()->index(0, 0));
		if(name.isEmpty()) return medium;
		for(int i = 0; i < tree->model()->rowCount(medium); i++) if(tree->model()->index(i, 0, medium).data().toString() == name) return tree->model()->index(i, 0, medium);
		return QModelIndex();
	};
	QTRY_VERIFY(at("A").isValid());
	tree->setCurrentIndex(at(QString()));
	QVERIFY(ready(win));
	QVERIFY(whole->isEnabled() && !folder->isEnabled() && !selected->isEnabled());		// that is the whole medium

	QVERIFY(photo("A/new.jpg", 4) && photo("B/new.jpg", 5));
	tree->setCurrentIndex(at("A"));
	QVERIFY(ready(win));
	QVERIFY(folder->isEnabled());
	folder->trigger();
	QVERIFY(done(2));
	QCOMPARE(win.queue()->orders().at(1).title(), QString("Part / A"));
	QCOMPARE(number("SELECT count(*) FROM Entry"), 4);
	QCOMPARE(number("SELECT count(*) FROM Entry e JOIN Folder f ON e.folder = f.id WHERE f.name = 'B'"), 1);

	QCOMPARE(number("DELETE FROM Preview"), 0);
	QAbstractItemView *list = win.findChild<QAbstractItemView *>("files");
	QVERIFY(list != nullptr);
	QTRY_COMPARE(list->model()->rowCount(), 3);
	list->setCurrentIndex(list->model()->index(0, 0));
	list->selectionModel()->select(list->model()->index(0, 0), QItemSelectionModel::ClearAndSelect);
	QVERIFY(selected->isEnabled());
	selected->trigger();
	QVERIFY(done(3));
	QCOMPARE(win.queue()->orders().at(2).part.files.size(), 1);
	QCOMPARE(number("SELECT count(DISTINCT entry) FROM Preview"), 1);

	// a part is remembered like any other job
	ScanQueue queue;
	queue.open(mDir.filePath("other.thumbarium"), true);
	ScanOrder order = win.queue()->orders().at(2);
	order.state		= ScanOrder::Paused;
	order.part.folders << EntryRef{7, 3, "x"};
	queue.add(order);
	ScanQueue again;
	again.open(mDir.filePath("other.thumbarium"), false);
	QCOMPARE(again.orders().size(), 1);
	const ScanPart part = again.orders().at(0).part;
	QCOMPARE(part.files.size(), 1);
	QCOMPARE(part.files.at(0).id, order.part.files.at(0).id);
	QCOMPARE(part.files.at(0).name, order.part.files.at(0).name);
	QCOMPARE(part.folders.size(), 1);
	QCOMPARE(part.folders.at(0).folder, DataBase::Id(3));
	ScanQueue::forget(mDir.filePath("other.thumbarium"));
}

THUMBARIUM_TEST_MAIN(TestUi)
#include "tst_ui.moc"
