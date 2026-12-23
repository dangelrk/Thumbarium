// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "mediareader.h"
#include "testfiles.h"

#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QtTest>

class TestMedia : public QObject
{
	Q_OBJECT

	private slots:
		void fileTypes();
		void photo();
		void smallPhotoIsNotEnlarged();
		void misnamedPhoto();
		void exif();
		void rawPhoto();
		void film();
		void filmCancelled();
		void document();
		void documentRotated();
		void documentLocked();
		void documentDamaged();
		void documentText_data();
		void documentText();
		void documentLarge();
		void documentStopped();
		void broken_data();
		void broken();
		void typeScript();
		void transportStream();
		void shortFilm();
		void exifWithoutTimeZone();
		void hugeRawHeader();
		void stopped();
		void fingerprint();

	private:
		QTemporaryDir mDir;
		MediaSettings mSettings;

		MediaResult read(const QString &name, const QByteArray &data)
		{
			const QString path = mDir.filePath(name);
			if(!TestFiles::write(path, data)) return MediaResult();
			return MediaReader::read(path, FileType::fromFileName(name), mSettings, [] { return false; });
		}
};

void TestMedia::fileTypes()
{
	QCOMPARE(FileType::fromFileName("a.JPG"), FileType::GT_IMAGE);
	QCOMPARE(FileType::fromFileName("a.b.cr3"), FileType::GT_RAWIMAGE);
	QCOMPARE(FileType::fromFileName("Star Trek 1080p x265.mkv"), FileType::GT_VIDEO);
	QCOMPARE(FileType::fromFileName("Rechnung.PDF"), FileType::GT_DOCUMENT);
	QCOMPARE(FileType::fromFileName("jpg"), FileType::GT_UNKNOWN);
}

void TestMedia::exif()
{
	const MediaResult result = read("exif.jpg", TestFiles::jpegWithExif(TestFiles::picture(1200, 800)));

	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(QSize(result.width, result.height), QSize(800, 1200));
	QCOMPARE(result.previews.at(1).size, QSize(533, 800));
	QCOMPARE(result.taken, QString("2019-07-31T12:34:56"));
	QCOMPARE(result.camera, QString("NIKON D70"));
	QVERIFY(result.latitude && result.longitude);
	QVERIFY(qAbs(*result.latitude + 33.51) < 0.0001);
	QVERIFY(qAbs(*result.longitude + 70.25) < 0.0001);
}

void TestMedia::rawPhoto()
{
	const MediaResult result = read("a.dng", TestFiles::dng(1200, 800));

	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(QSize(result.width, result.height), QSize(800, 1200));
	QCOMPARE(result.camera, QString("Test Camera"));

	// the bright left half is on top after turning
	const QImage image = QImage::fromData(result.previews.at(1).jpeg);
	QVERIFY(image.height() > image.width());
	QVERIFY(qGray(image.pixel(image.width() / 2, image.height() / 4)) > qGray(image.pixel(image.width() / 2, image.height() * 3 / 4)) + 50);

	QVERIFY(!read("broken.cr2", QByteArray(5000, 'x')).ok);
	QVERIFY(!read("short.dng", TestFiles::dng(1200, 800).left(500)).ok);
}

void TestMedia::photo()
{
	const MediaResult result = read("a.jpg", TestFiles::encoded(TestFiles::picture(3000, 2000), "JPG"));

	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(QSize(result.width, result.height), QSize(3000, 2000));
	QCOMPARE(result.previews.size(), 2);
	QCOMPARE(result.previews.at(0).kind, MediaPreview::Thumb);
	QCOMPARE(result.previews.at(1).kind, MediaPreview::Large);
	QCOMPARE(QImage::fromData(result.previews.at(0).jpeg).width(), 256);
	QCOMPARE(QImage::fromData(result.previews.at(1).jpeg).width(), 800);
}

void TestMedia::smallPhotoIsNotEnlarged()
{
	const MediaResult result = read("small.png", TestFiles::encoded(TestFiles::picture(40, 30), "PNG"));

	QVERIFY(result.ok);
	QCOMPARE(result.previews.at(1).size, QSize(40, 30));
}

void TestMedia::misnamedPhoto()
{
	QVERIFY(read("really-a-png.jpg", TestFiles::encoded(TestFiles::picture(300, 200), "PNG")).ok);
}

void TestMedia::film()
{
	const MediaResult result = read("film.avi", TestFiles::avi(320, 240, 100, 5));

	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.codec, QString("mjpeg"));
	QCOMPARE(QSize(result.width, result.height), QSize(320, 240));
	QCOMPARE(result.durationMs, 20000);
	QCOMPARE(result.previews.size(), 1 + mSettings.framesPerVideo);
	QCOMPARE(result.previews.at(0).kind, MediaPreview::Thumb);

	// all pictures differ, so the seeking works
	QSet<QByteArray> different;
	for(const MediaPreview &preview : result.previews.mid(1)) different.insert(preview.jpeg);
	QCOMPARE(different.size(), mSettings.framesPerVideo);

	// and the colours are right: 1818 ms is nearest to frame 9
	const QColor expected = QColor::fromHsv((9 * 47) % 360, 200, 200);
	const QColor actual	  = QImage::fromData(result.previews.at(1).jpeg).pixelColor(5, 5);
	QVERIFY2(qAbs(expected.red() - actual.red()) < 12 && qAbs(expected.green() - actual.green()) < 12 && qAbs(expected.blue() - actual.blue()) < 12,
			 qPrintable(expected.name() + " " + actual.name()));
}

void TestMedia::filmCancelled()
{
	const QString path = mDir.filePath("cancel.avi");
	QVERIFY(TestFiles::write(path, TestFiles::avi(320, 240, 100, 5)));

	int calls = 0;
	const MediaResult result = MediaReader::read(path, FileType::GT_VIDEO, mSettings, [&calls] { return ++calls > 20; });
	QVERIFY(result.previews.size() < mSettings.framesPerVideo);
}

void TestMedia::document()
{
	mSettings.documentSize = 1000;		// independent of the size for photos
	const MediaResult result = read("a.pdf", TestFiles::pdf(3, 595, 842));
	mSettings = MediaSettings();

	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.pages, 3);
	QCOMPARE(QSize(result.pageWidth, result.pageHeight), QSize(210, 297));
	QCOMPARE(result.title, QString("Ein Titel"));
	QCOMPARE(result.author, QString::fromUtf8("Erika M\xc3\xbcller"));
	QCOMPARE(result.codec, QString("pdf"));
	QCOMPARE(result.previews.size(), 2);
	QCOMPARE(result.previews.at(0).kind, MediaPreview::Thumb);
	QCOMPARE(result.previews.at(1).size, QSize(707, 1000));
	const QImage page = QImage::fromData(result.previews.at(1).jpeg);
	const QColor top = page.pixelColor(350, 200), bottom = page.pixelColor(350, 800);
	QVERIFY((top.red() > 230) && (top.green() < 25) && (top.blue() < 25));
	QVERIFY((bottom.red() > 230) && (bottom.green() > 230) && (bottom.blue() > 230));
}

void TestMedia::documentRotated()
{
	const MediaResult result = read("turned.pdf", TestFiles::pdf(1, 595, 842, "/Rotate 90"));

	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(QSize(result.pageWidth, result.pageHeight), QSize(297, 210));
	const QImage page = QImage::fromData(result.previews.at(1).jpeg);
	QCOMPARE(page.width(), 1280);
	QVERIFY(page.pixelColor(200, 400).green() > 230);		// the upper half is on the right now
	QVERIFY(page.pixelColor(1000, 400).green() < 25);
}

void TestMedia::documentLocked()
{
	const QByteArray  key	 = "<" + QByteArray(64, 'a') + ">";
	const MediaResult result = read("locked.pdf", TestFiles::pdf(1, 595, 842, QByteArray(), "/ID [<00> <00>] /Encrypt << /Filter /Standard /V 1 /R 2 /P -4 /O " + key + " /U " + key + " >>"));

	QVERIFY(!result.ok);
	QVERIFY(result.previews.isEmpty());
	QVERIFY2(result.error.contains("password"), qPrintable(result.error));
}

void TestMedia::documentDamaged()
{
	const QByteArray good = TestFiles::pdf(3, 595, 842);

	QVERIFY(!read("none.pdf", "no PDF at all").ok);
	QVERIFY(!read("none.pdf", TestFiles::pdf(0, 595, 842)).ok);
	QVERIFY(!read("none.pdf", good.left(100)).ok);
	QVERIFY(!read("none.pdf", QByteArray(100000, '[')).error.isEmpty());
	// the table at the end is lost, the pages can still be found
	const MediaResult result = read("cut.pdf", good.left(good.indexOf("xref")));
	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.pages, 3);
}

// Text with one of the fonts that are not in the file
void TestMedia::documentText_data()
{
	QTest::addColumn<QByteArray>("font");

	QTest::newRow("Helvetica") << QByteArray("/Subtype /Type1 /BaseFont /Helvetica");
	QTest::newRow("Times")	   << QByteArray("/Subtype /Type1 /BaseFont /Times-Roman");
	QTest::newRow("Arial")	   << QByteArray("/Subtype /TrueType /BaseFont /Arial");
	QTest::newRow("Symbol")	   << QByteArray("/Subtype /Type1 /BaseFont /Symbol");
}

void TestMedia::documentText()
{
	QFETCH(QByteArray, font);
	const MediaResult result = read("text.pdf", TestFiles::pdf(1, 595, 842, "/Resources << /Font << /F1 << /Type /Font " + font + " >> >> >>", QByteArray(), "BT /F1 150 Tf 60 400 Td (Hallo) Tj ET"));

	QVERIFY2(result.ok, qPrintable(result.error));
	const QImage page = QImage::fromData(result.previews.at(1).jpeg);
	int dark = 0;
	for(int y = 0; y < page.height(); y++) {
		for(int x = 0; x < page.width(); x++) dark += (qGray(page.pixel(x, y)) < 80);
	}
	QVERIFY2((dark > 5000) && (dark < page.width() * page.height() / 3), qPrintable(QString::number(dark)));
}

// More than fits into a pipe at once
void TestMedia::documentLarge()
{
	const MediaResult result = read("large.pdf", TestFiles::pdf(1, 595, 842) + QByteArray(5000000, '%') + "\n" + "startxref\n0\n%%EOF\n");

	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.previews.size(), 2);
}

// A pattern of far too many tiles keeps MuPDF busy for a very long time
void TestMedia::documentStopped()
{
	const QByteArray extra = "/Resources << /Pattern << /P 6 0 R >> >>";
	const QString path = mDir.filePath("stop.pdf");
	QByteArray	  data	= TestFiles::pdf(1, 595, 842, extra, QByteArray(), "/Pattern cs /P scn 0 0 595 842 re f");
	data.insert(data.indexOf("xref"), "6 0 obj\n<< /Type /Pattern /PatternType 1 /PaintType 1 /TilingType 1 /BBox [0 0 200 200] /XStep 0.05 /YStep 0.05 /Resources << >> /Length 25 >>\nstream\n1 0 0 rg 0 0 200 200 re f\nendstream\nendobj\n");
	QVERIFY(TestFiles::write(path, data));		// the table is wrong now, but gets repaired

	QElapsedTimer timer;
	timer.start();
	const MediaResult result = MediaReader::read(path, FileType::GT_DOCUMENT, mSettings, [&timer] { return timer.elapsed() > 1500; });
	QVERIFY(!result.ok);
	QVERIFY(timer.elapsed() >= 1500);		// really busy until then
	QVERIFY2(timer.elapsed() < 6000, qPrintable(QString::number(timer.elapsed())));
}

void TestMedia::broken_data()
{
	QTest::addColumn<QString>("name");
	QTest::addColumn<QByteArray>("data");
	for(const char *name : {"a.jpg", "a.png", "a.mkv", "a.mp4", "a.cr2", "a.heic", "a.m2ts"}) {
		QTest::addRow("text in %s", name) << name << QByteArray("G not what the name says");
		QTest::addRow("empty %s", name) << name << QByteArray();
	}
	QTest::newRow("cut jpg") << "b.jpg" << TestFiles::encoded(TestFiles::picture(300, 200), "JPG").left(200);
	QTest::newRow("cut avi") << "b.avi" << TestFiles::avi(320, 240, 10, 5).left(300);
}

void TestMedia::broken()
{
	QFETCH(QString, name);
	QFETCH(QByteArray, data);

	const MediaResult result = read(name, data);
	QVERIFY(!result.ok);
	QVERIFY(!result.error.isEmpty());
}

void TestMedia::typeScript()
{
	const MediaResult result = read("app.ts", "import { x } from 'y';");
	QVERIFY(result.ok);
	QVERIFY(result.notMedia);
}

void TestMedia::fingerprint()
{
	QByteArray data(300000, 'x');
	const QByteArray first = read("a.mp3", data).fingerprint;
	QCOMPARE(first.size(), 20);
	QCOMPARE(read("b.mp3", data).fingerprint, first);
	data[data.size() - 1] = 'y';
	QVERIFY(read("c.mp3", data).fingerprint != first);
	data.chop(1);
	QVERIFY(read("d.mp3", data).fingerprint != first);
}

void TestMedia::transportStream()
{
	// no pictures inside, but it must be recognised, also when cut off in a packet
	const QByteArray packets = (QByteArray("\x47\x1f\xff\x10", 4) + QByteArray(184, 'x')).repeated(200);
	QVERIFY(!read("a.ts", packets).notMedia);
	QVERIFY(!read("b.ts", packets.mid(100)).notMedia);
	QVERIFY(!read("c.ts", ("time" + packets.left(188)).repeated(200)).notMedia);
	QVERIFY(read("d.ts", "GGGG import { a } from 'b';\n" + QByteArray(3000, ' ')).notMedia);
}

void TestMedia::shortFilm()
{
	const MediaResult result = read("short.avi", TestFiles::avi(320, 240, 3, 5));
	QVERIFY2(result.ok, qPrintable(result.error));
	QVERIFY(result.previews.size() >= 3);
	QVERIFY(result.previews.size() <= 4);		// title and each picture once
}

void TestMedia::exifWithoutTimeZone()
{
	// does not exist as German local time
	QByteArray jpeg = TestFiles::jpegWithExif(TestFiles::picture(400, 300));
	jpeg.replace("2019:07:31 12:34:56", "2019:03:31 02:30:00");
	QCOMPARE(read("gap.jpg", jpeg).taken, QString("2019-03-31T02:30:00"));
}

void TestMedia::hugeRawHeader()
{
	QByteArray data = TestFiles::dng(1200, 800).left(5000);
	data.replace(QByteArray("\x00\x01\x04\x00\x01\x00\x00\x00\xb0\x04\x00\x00", 12), QByteArray("\x00\x01\x04\x00\x01\x00\x00\x00\x60\xea\x00\x00", 12));
	data.replace(QByteArray("\x01\x01\x04\x00\x01\x00\x00\x00\x20\x03\x00\x00", 12), QByteArray("\x01\x01\x04\x00\x01\x00\x00\x00\x30\x75\x00\x00", 12));
	QElapsedTimer timer;
	timer.start();
	QVERIFY(!read("huge.dng", data).ok);
	QVERIFY(timer.elapsed() < 2000);
}

void TestMedia::stopped()
{
	const QString path = mDir.filePath("large.jpg");
	QVERIFY(TestFiles::write(path, QByteArray(200 * 1024 * 1024, 'x')));
	int asked = 0;
	QVERIFY(!MediaReader::read(path, FileType::GT_IMAGE, mSettings, [&asked] { asked++; return true; }).ok);
	QVERIFY(asked > 0);
	QVERIFY(asked < 10);
}

THUMBARIUM_TEST_MAIN(TestMedia)
#include "tst_media.moc"
