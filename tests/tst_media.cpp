// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "catalogsettings.h"
#include "comicreader.h"
#include "mediareader.h"
#include "fitsreader.h"
#include "rawreader.h"
#include "photometadata.h"
#include "testfiles.h"
#include "videoreader.h"

#include <QDateTime>
#include <QTimeZone>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QBuffer>
#include <QImageWriter>
#include <QtTest>

#include <cstring>
#include <limits>

#ifdef Q_OS_WIN
#include <windows.h>
#include <winioctl.h>
#include <io.h>
#endif

class TestMedia : public QObject
{
	Q_OBJECT

	private slots:
		void unusual();
		void fileTypes();
		void photo();
		void smallPhotoIsNotEnlarged();
		void misnamedPhoto();
		void exif();
		void sameFramesAgain();
		void moreFrames();
		void framesBetweenKeyFrames();
		void bestTitle();
		void amigaPictures();
		void amigaAnimation();
		void amigaSound();
		void contentDecides();
		void damagedAmigaFiles();
		void fonts();
		void damagedFonts();
		void installedFonts();
		void exifSettings();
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
		void drawings();
		void fits();
		void damagedFits();
		void fitsBrightSky();
		void filmWithPalette();
		void smallPictureInPdf();
		void smallFilmIsNotEnlarged();
		void manyScans();
		void targa();
		void musicWithCover();
		void oneKeyFrame();
		void failingDrive();
		void fingerprint();
		void music();
		void texts_data();
		void texts();
		void office();
		void archives();
		void damagedArchives();
		void comics_data();
		void comics();
		void comicPages();
		void comicProblems();
		void damagedComics();
		void largeComics();
		void turnOnTheDrive();
		void withoutIndex();

	private:
		QTemporaryDir mDir;
		MediaSettings mSettings;

		SettingsFunction fixed() const
		{
			return [settings = mSettings](FileType::Generic type) {
				const MediaSettings usual;
				return ((settings.previewSize == usual.previewSize) && (settings.quality == usual.quality)) ? CatalogSettings::defaults(type) : settings;
			};
		}

		MediaResult read(const QString &name, const QByteArray &data)
		{
			const QString path = mDir.filePath(name);
			if(!TestFiles::write(path, data)) return MediaResult();
			return MediaReader::read(path, FileType::fromFileName(name), fixed(), [] { return false; });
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

void TestMedia::exifSettings()
{
	const QByteArray	photo  = TestFiles::jpegWithMore(TestFiles::picture(1200, 800));
	const MediaResult	result = read("more.jpg", photo);
	QVERIFY(result.ok);
	const QMap<QString, QString> expected = {{"aperture", "2.8"}, {"exposure", "1/250"}, {"iso", "400"}, {"bias", "-0.7"}, {"flash", "1"}, {"focal", "50"}, {"focal35", "75"}, {"lens", "Nikkor 50mm f/1.8"},
		{"photographer", QString::fromUtf8("J\xc3\xb6rg")}, {"copyright", "frei"}, {"description", "Sonnenaufgang"}, {"comment", "Notiz"}, {"software", "Programm 1.0"}};
	QCOMPARE(result.extra, expected);
	QVERIFY(read("none.jpg", TestFiles::encoded(TestFiles::picture(1200, 800), "JPG")).extra.isEmpty());

	// nothing of it may be trusted
	for(int i = 30; i < 1300; i += 7) {
		QByteArray damaged = photo;
		damaged[i] = '\xff';
		QVERIFY(read("damaged.jpg", damaged).ok);
	}
	QCOMPARE(PhotoMetadata::exposure(1.0 / 60.0), QString("1/60"));
	QCOMPARE(PhotoMetadata::exposure(2.5), QString("2.5"));
	QVERIFY(PhotoMetadata::exposure(0.0).isEmpty());
	QVERIFY(PhotoMetadata::aperture(0.0).isEmpty());
	QCOMPARE(PhotoMetadata::aperture(11.0), QString("11"));
}

static bool isNear(QRgb a, QRgb b)
{
	return (qAbs(qRed(a) - qRed(b)) < 24) && (qAbs(qGreen(a) - qGreen(b)) < 24) && (qAbs(qBlue(a) - qBlue(b)) < 24);
}

void TestMedia::amigaPictures()
{
	using namespace TestFiles;
	const QList<QRgb> four = {qRgb(0, 0, 0), qRgb(255, 255, 255), qRgb(255, 0, 0), qRgb(0, 0, 255)};
	const auto stripes = [](int x, int) { return x / 80; };		// all four colours from left to right
	const auto check = [&](const MediaResult &result) {
		if(!result.ok || (result.type != FileType::GT_IMAGE) || (result.width != 320) || (result.height != 200)) return false;
		const QImage image = QImage::fromData(result.previews.constLast().jpeg);
		for(int i = 0; i < 4; i++) if(!isNear(image.pixel(image.width() * (2 * i + 1) / 8, image.height() / 2), four.at(i))) return false;
		return true;
	};

	const QByteArray texts = iffChunk("AUTH", "Erika") + iffChunk("NAME", "Bild") + iffChunk("ANNO", "Notiz") + iffChunk("(c) ", "1989");
	const QByteArray ilbm = form("ILBM", bitmapHeader(320, 200, 2) + texts + colors(four) + iffChunk("BODY", planes(320, 200, 2, false, stripes)));
	const MediaResult result = read("a.iff", ilbm);
	QVERIFY2(check(result), qPrintable(result.error));
	QCOMPARE(result.title, QString("Bild"));
	QCOMPARE(result.author, QString("Erika"));
	QCOMPARE(result.extra.value("comment"), QString("Notiz"));
	QCOMPARE(result.extra.value("copyright"), QString("1989"));
	const QImage large = QImage::fromData(result.previews.constLast().jpeg);
	QCOMPARE(large.width(), 320);
	QCOMPARE(large.height(), 220);		// the pixels are higher than wide
	QVERIFY(check(read("a.lbm", ilbm)));
	QVERIFY(check(read("Bild", ilbm)));		// without a suffix

	QVERIFY(check(read("a.acbm", form("ACBM", bitmapHeader(320, 200, 2) + colors(four) + iffChunk("ABIT", planes(320, 200, 2, true, stripes))))));

	// half as bright: 32 colours more
	const QByteArray ehb = form("ILBM", bitmapHeader(320, 200, 6) + colors(QList<QRgb>(32, qRgb(200, 100, 0))) + iffChunk("CAMG", bigEndian(0x80, 4)) + iffChunk("BODY", planes(320, 200, 6, false, [](int, int) { return 33; })));
	MediaResult special = read("ehb.iff", ehb);
	QVERIFY2(special.ok, qPrintable(special.error));
	QVERIFY(isNear(QImage::fromData(special.previews.constLast().jpeg).pixel(100, 100), qRgb(100, 50, 0)));

	// hold and modify: black, and from the second pixel on as red as it can be
	const QByteArray ham = form("ILBM", bitmapHeader(320, 200, 6) + colors(QList<QRgb>(16, qRgb(0, 0, 0))) + iffChunk("CAMG", bigEndian(0x800, 4)) + iffChunk("BODY", planes(320, 200, 6, false, [](int x, int) { return (x == 0) ? 0 : 0x2f; })));
	special = read("a.ham", ham);
	QVERIFY2(special.ok, qPrintable(special.error));
	QVERIFY(isNear(QImage::fromData(special.previews.constLast().jpeg).pixel(100, 100), qRgb(255, 0, 0)));

	// narrow pixels of the high resolution: lines are doubled, no column is lost
	special = read("hires.iff", form("ILBM", bitmapHeader(640, 200, 2, 5, 11) + colors(four) + iffChunk("BODY", planes(640, 200, 2, false, stripes))));
	QVERIFY(special.ok);
	QCOMPARE(QImage::fromData(special.previews.constLast().jpeg).size(), QSize(640, 440));
	QCOMPARE(special.height, 200);
}

void TestMedia::amigaAnimation()
{
	mSettings = MediaSettings();
	MediaResult result = read("a.anim", TestFiles::anim(120));
	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.type, FileType::GT_VIDEO);
	QCOMPARE(result.width, 320);
	QCOMPARE(result.height, 64);
	QVERIFY2(qAbs(result.durationMs - 12000) <= 100, qPrintable(QString::number(result.durationMs)));
	QCOMPARE(result.extra.value("comment"), QString("Gemacht im Test"));
	QCOMPARE(result.previews.size(), mSettings.framesPerVideo + 1);

	// each one further than the last, and in its own colours
	qint64 time = -1;
	for(int i = 1; i < result.previews.size(); i++) {
		const MediaPreview &preview = result.previews.at(i);
		const QImage		image	= QImage::fromData(preview.jpeg);
		QVERIFY(preview.timeMs > time);
		time = preview.timeMs;
		const double part = static_cast<double>(time) / result.durationMs;
		QVERIFY(isNear(image.pixel(4, image.height() / 2), (part < 0.5) ? qRgb(255, 255, 255) : qRgb(0, 255, 0)));
		QVERIFY(isNear(image.pixel(qMax(0, static_cast<int>(image.width() * part) - 14), image.height() / 2), (part < 0.5) ? qRgb(255, 255, 255) : qRgb(0, 255, 0)));
		QVERIFY(isNear(image.pixel(qMin(image.width() - 1, static_cast<int>(image.width() * part) + 14), image.height() / 2), qRgb(0, 0, 0)));
	}

	result = read("short.iff", TestFiles::anim(3, 0, false));		// also called like a picture, and without times
	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.type, FileType::GT_VIDEO);
	QVERIFY(result.previews.size() <= 4);
	QVERIFY(result.durationMs > 0);
}

void TestMedia::amigaSound()
{
	MediaResult result = read("a.8svx", TestFiles::svx(16000, 8000, TestFiles::iffChunk("NAME", "Glocke")));
	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.type, FileType::GT_AUDIO);
	QCOMPARE(result.title, QString("Glocke"));
	QVERIFY2(qAbs(result.durationMs - 2000) < 100, qPrintable(QString::number(result.durationMs)));
	QVERIFY(read("a.iff", TestFiles::svx(16000, 8000)).ok);
	QCOMPARE(read("a.iff", TestFiles::svx(16000, 8000)).type, FileType::GT_AUDIO);
	QVERIFY(read("fib.svx", TestFiles::svx(16000, 8000, QByteArray(), 1)).ok);

	for(const char *name : {"intro.mod", "mod.intro", "Intro"}) {
		result = read(name, TestFiles::module("Intro 1990", {"", "Gruss an", "", "Erika\1"}));
		QVERIFY2(result.ok, name);
		QCOMPARE(result.type, FileType::GT_AUDIO);
		QCOMPARE(result.codec, QString("mod"));
		QCOMPARE(result.title, QString("Intro 1990"));
		QCOMPARE(result.info, QString("Gruss an\n\nErika"));
	}
	QVERIFY(read("a.mod", TestFiles::module("x", {}, "8CHN")).audio.startsWith("8"));
	QVERIFY(read("a.mod", TestFiles::module("x", {}, "16CH")).audio.startsWith("16"));
}

void TestMedia::contentDecides()
{
	QCOMPARE(FileType::suffix("mod.intro"), QString("mod"));
	QCOMPARE(FileType::suffix("mod.txt"), QString("txt"));
	QCOMPARE(FileType::suffix("mod.rs"), QString("rs"));
	QCOMPARE(FileType::suffix("mod"), QString());

	// only the name looks like it
	for(const auto &[name, data] : {std::make_pair("go.mod", QByteArray("module example.org/x\n")), std::make_pair("a.anim", QByteArray("%YAML 1.1\n")), std::make_pair("a.iff", QByteArray("FOR4xxxxCIMG")),
			std::make_pair("LICENSE", QByteArray("Some text")), std::make_pair("empty", QByteArray())}) {
		const MediaResult result = read(name, data);
		QVERIFY2(result.ok, name);
		QCOMPARE(result.type, FileType::GT_UNKNOWN);
		QVERIFY(result.previews.isEmpty());
		QVERIFY2(!result.fingerprint.isEmpty(), name);		// nobody has to look again
	}

	// others without a suffix as well
	QCOMPARE(read("Foto", TestFiles::encoded(TestFiles::picture(300, 200), "JPG")).type, FileType::GT_IMAGE);
	QVERIFY(read("Foto", TestFiles::encoded(TestFiles::picture(300, 200), "JPG")).ok);
	QCOMPARE(read("Brief", TestFiles::pdf(1, 595, 842)).type, FileType::GT_DOCUMENT);
	QCOMPARE(read("Schrift", TestFiles::font()).type, FileType::GT_FONT);
	QCOMPARE(read("Film", TestFiles::avi(320, 240, 20, 5)).type, FileType::GT_VIDEO);
}

void TestMedia::damagedAmigaFiles()
{
	const QByteArray anim = TestFiles::anim(12), sound = TestFiles::svx(2000, 8000);
	for(int i = 12; i < 900; i += 13) {
		QByteArray damaged = anim;
		damaged.replace(i, 3, "\xff\xff\xff");
		read("damaged.anim", damaged);
		read("cut.anim", anim.left(i));
		if(i > 60) continue;
		damaged = sound;
		damaged.replace(i, 3, "\xff\xff\xff");
		read("damaged.8svx", damaged);
	}
	read("cut.mod", TestFiles::module("x", {}).left(1084));
}

// How much of a picture is not white, in percent
static double inked(const QByteArray &jpeg)
{
	const QImage image = QImage::fromData(jpeg).convertToFormat(QImage::Format_Grayscale8);
	qint64		 dark  = 0;

	for(int y = 0; y < image.height(); y++) for(int x = 0; x < image.width(); x++) if(image.constScanLine(y)[x] < 128) dark++;
	return image.isNull() ? 0.0 : 100.0 * static_cast<double>(dark) / (static_cast<double>(image.width()) * image.height());
}

void TestMedia::fonts()
{
	const QByteArray font = TestFiles::font();
	MediaResult		 result = read("a.ttf", font);
	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.codec, QString("truetype"));
	QCOMPARE(result.title, QString("Testschrift Regular"));
	QCOMPARE(result.extra, (QMap<QString, QString>{{"family", "Testschrift"}, {"style", "Regular"}, {"version", "Version 1.5"}, {"designer", "Erika Muster"}, {"glyphs", "59"}}));
	QCOMPARE(result.previews.size(), 2);
	QCOMPARE(result.previews.at(0).kind, MediaPreview::Thumb);
	QCOMPARE(result.previews.at(1).kind, MediaPreview::Large);
	const double small = inked(result.previews.at(0).jpeg), large = inked(result.previews.at(1).jpeg);
	QVERIFY2((small > 10.0) && (small < 60.0), qPrintable(QString::number(small)));
	QVERIFY2((large > 2.0) && (large < 50.0), qPrintable(QString::number(large)));

	result = read("a.woff", TestFiles::woff(font));
	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.codec, QString("woff"));
	QCOMPARE(result.title, QString("Testschrift Regular"));

	// signs only, in the private part of Unicode
	result = read("signs.ttf", TestFiles::font(0xf021, 20, "Zeichen"));
	QVERIFY2(result.ok, qPrintable(result.error));
	QVERIFY(inked(result.previews.at(0).jpeg) > 5.0);
	QVERIFY(inked(result.previews.at(1).jpeg) > 1.0);

	// two in one file, their tables count from its start
	QByteArray collection = "ttcf" + TestFiles::bigEndian(0x10000, 4) + TestFiles::bigEndian(2, 4) + TestFiles::bigEndian(20, 4) + TestFiles::bigEndian(20, 4), moved = font;
	for(int i = 0; i < 8; i++) moved.replace(12 + i * 16 + 8, 4, TestFiles::bigEndian(qFromBigEndian<quint32>(font.constData() + 12 + i * 16 + 8) + 20, 4));
	result = read("a.ttc", collection + moved);
	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.extra.value("fonts"), QString("2"));
	QCOMPARE(result.extra.value("family"), QString("Testschrift"));
}

void TestMedia::damagedFonts()
{
	QVERIFY(!read("a.ttf", "not a font at all").ok);
	QVERIFY(read("a.ttf", "not a font at all").error.contains("font"));
	const QByteArray font = TestFiles::font(), web = TestFiles::woff(font);
	QVERIFY(!read("a.woff", web.left(200)).ok);
	// whatever happens, the program goes on
	for(int i = 5; i < 260; i += 11) {
		QByteArray damaged = font;
		damaged.replace(i, 4, "\xff\xff\xff\xff");
		read("damaged.ttf", damaged);
		damaged = web;
		damaged.replace(i, 4, "\xff\xff\xff\xff");
		read("damaged.woff", damaged);
	}
}

// THUMBARIUM_FONTS=<folder> with real ones, their pictures go to THUMBARIUM_SHOTS
void TestMedia::installedFonts()
{
	const QDir folder(qEnvironmentVariable("THUMBARIUM_FONTS"));
	if(folder.path() == ".") QSKIP("no folder with fonts was given");
	const QStringList files = folder.entryList({"*.ttf", "*.otf", "*.ttc"}, QDir::Files);
	int				  failed = 0;
	for(const QString &name : files) {
		const MediaResult result = MediaReader::read(folder.filePath(name), FileType::GT_FONT, [](FileType::Generic type) { return CatalogSettings::defaults(type); }, [] { return false; });
		if(!result.ok) failed++;
		if(!result.ok) qInfo("%s: %s", qPrintable(name), qPrintable(result.error));
		for(const MediaPreview &preview : result.previews) TestFiles::write(qEnvironmentVariable("THUMBARIUM_SHOTS") + "/" + name + QString::number(preview.kind) + ".jpg", preview.jpeg);
	}
	QCOMPARE(failed, 0);
}

// What is stored as the time of a picture leads to the same picture again
void TestMedia::sameFramesAgain()
{
	mSettings = MediaSettings();
	const QString path = mDir.filePath("again.avi");
	for(const int rate : {5, 24, 25}) {
		QVERIFY(TestFiles::write(path, TestFiles::avi(320, 240, 700, rate)));
		MediaResult first = MediaReader::read(path, FileType::GT_VIDEO, fixed(), [] { return false; });
		QVERIFY(first.ok);
		for(int round = 0; round < 2; round++) {
			ReadOptions options;
			for(const MediaPreview &preview : std::as_const(first.previews)) if(preview.kind == MediaPreview::Frame) options.times << preview.timeMs;
			QVERIFY(options.times.size() > 5);
			options.times.removeAt(3);
			const MediaResult second = MediaReader::read(path, FileType::GT_VIDEO, fixed(), [] { return false; }, options);
			QVERIFY(second.ok);
			QCOMPARE(second.previews.size(), options.times.size() + 1);
			for(int i = 0; i < options.times.size(); i++) {
				QCOMPARE(second.previews.at(i + 1).timeMs, options.times.at(i));
				QCOMPARE(second.previews.at(i + 1).jpeg, first.previews.at((i < 3) ? i + 1 : i + 2).jpeg);
			}
			first = second;
		}
	}

	// behind the end; and if nothing is left, as usual
	ReadOptions options;
	options.times = {1000, 99999999};
	QCOMPARE(MediaReader::read(path, FileType::GT_VIDEO, fixed(), [] { return false; }, options).previews.size(), 2);
	options.times = {99999999};
	QCOMPARE(MediaReader::read(path, FileType::GT_VIDEO, fixed(), [] { return false; }, options).previews.size(), mSettings.framesPerVideo + 1);

	// one that somebody chose for the film: among the others, in its order, and their number stays
	for(const qint64 title : {qint64(1), qint64(1234), qint64(1999)}) {
		ReadOptions chosen;
		chosen.title = title;
		const MediaResult film = MediaReader::read(path, FileType::GT_VIDEO, fixed(), [] { return false; }, chosen);
		QCOMPARE(film.previews.size(), mSettings.framesPerVideo + 1);
		options.times = {(title == 1) ? 0 : title};
		const MediaResult alone = MediaReader::read(path, FileType::GT_VIDEO, fixed(), [] { return false; }, options);
		int found = 0;
		for(int i = 1; i < film.previews.size(); i++) {
			QCOMPARE(film.previews.at(i).position, i - 1);
			if(i > 1) QVERIFY(film.previews.at(i).timeMs > film.previews.at(i - 1).timeMs);
			if(film.previews.at(i).jpeg == alone.previews.at(1).jpeg) found++;
		}
		QCOMPARE(found, 1);
	}

	const QString anim = mDir.filePath("again.anim");
	QVERIFY(TestFiles::write(anim, TestFiles::anim(60)));
	options.times = {500, 2000};
	const MediaResult result = MediaReader::read(anim, FileType::GT_VIDEO, fixed(), [] { return false; }, options);
	QCOMPARE(result.previews.size(), 3);
	QVERIFY((result.previews.at(1).timeMs <= 500) && (result.previews.at(1).timeMs > 400));		// when the picture began
	options.times = {result.previews.at(1).timeMs, result.previews.at(2).timeMs};
	const MediaResult same = MediaReader::read(anim, FileType::GT_VIDEO, fixed(), [] { return false; }, options);
	QCOMPARE(same.previews.at(1).timeMs, options.times.at(0));
	QCOMPARE(same.previews.at(2).jpeg, result.previews.at(2).jpeg);
}

void TestMedia::moreFrames()
{
	mSettings = MediaSettings();
	for(const auto &[name, data] : {std::make_pair("more.avi", TestFiles::avi(320, 240, 700, 24)), std::make_pair("more.anim", TestFiles::anim(100))}) {
		const QString path = mDir.filePath(name);
		QVERIFY(TestFiles::write(path, data));
		QFile film(path);
		QVERIFY(film.open(QIODevice::ReadOnly));
		QList<qint64> known = {0, 1000, 2000};
		QSet<qint64>  all(known.cbegin(), known.cend());
		for(int round = 0; round < 3; round++) {
			int found = 0;
			const QString error = VideoReader::readFrames(&film, 6, known, mSettings, [] { return false; }, [&](const MediaPreview &frame) {
				found++;
				known << frame.timeMs;
				all << frame.timeMs;
				QVERIFY(!QImage::fromData(frame.jpeg).isNull());
			});
			QVERIFY2(error.isEmpty(), qPrintable(error));
			QVERIFY(found >= 5);
		}
		QCOMPARE(all.size(), known.size());		// never one twice
	}
	QBuffer broken;
	broken.setData("nothing");
	QVERIFY(broken.open(QIODevice::ReadOnly));
	QVERIFY(!VideoReader::readFrames(&broken, 6, {}, mSettings, [] { return false; }, [](const MediaPreview &) {}).isEmpty());
}

// Most pictures of real films need the ones around them. The file is made by the
// encoder of Windows: 200 pictures, a key frame every 40, two B frames in between.
void TestMedia::framesBetweenKeyFrames()
{
	mSettings = MediaSettings();
	const QString path = QFINDTESTDATA("data/bframes.mp4");
	QVERIFY(!path.isEmpty());
	QFile film(path);
	QVERIFY(film.open(QIODevice::ReadOnly));
	QList<qint64> known;
	for(int round = 0; round < 5; round++) {
		QList<MediaPreview> found;
		const QString error = VideoReader::readFrames(&film, 6, known, mSettings, [] { return false; }, [&](const MediaPreview &frame) { found << frame; });
		QVERIFY2(error.isEmpty(), qPrintable(error));
		QVERIFY(found.size() >= 5);
		for(const MediaPreview &frame : std::as_const(found)) {
			known << frame.timeMs;
			ReadOptions options;
			options.times = {frame.timeMs};
			const MediaResult alone = MediaReader::read(path, FileType::GT_VIDEO, fixed(), [] { return false; }, options);
			QCOMPARE(alone.previews.size(), 2);
			QCOMPARE(alone.previews.at(1).timeMs, frame.timeMs);
			QCOMPARE(alone.previews.at(1).jpeg, frame.jpeg);
		}
	}
	QCOMPARE(QSet<qint64>(known.cbegin(), known.cend()).size(), known.size());
}

void TestMedia::bestTitle()
{
	QImage black(100, 80, QImage::Format_RGB32);
	black.fill(Qt::black);
	const auto frame = [](const QImage &image, qint64 ms) {
		MediaPreview preview = MediaReader::makePreview(image, MediaPreview::Frame, 100, 85);
		preview.timeMs = ms;
		return preview;
	};
	QCOMPARE(VideoReader::titleFrame({}, 1000), -1);
	QCOMPARE(VideoReader::titleFrame({frame(black, 0)}, 1000), 0);
	QCOMPARE(VideoReader::titleFrame({frame(black, 0), frame(TestFiles::picture(100, 80), 100), frame(TestFiles::picture(100, 80, 3), 200)}, 1000), 1);
	QCOMPARE(VideoReader::titleFrame({frame(black, 0), frame(TestFiles::picture(100, 80), 900)}, 1000), 0);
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
	const MediaResult result = MediaReader::read(path, FileType::GT_VIDEO, fixed(), [&calls] { return ++calls > 20; });
	QVERIFY(result.previews.size() < mSettings.framesPerVideo);
}

void TestMedia::document()
{
	mSettings.previewSize = 1000;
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
	const MediaResult result = MediaReader::read(path, FileType::GT_DOCUMENT, fixed(), [&timer] { return timer.elapsed() > 1500; });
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
	QCOMPARE(read("c.mp3", data).fingerprint, first);		// the end of large files is not read
	QVERIFY(read("c.jpg", data).fingerprint != read("a.jpg", QByteArray(300000, 'x')).fingerprint);
	data.chop(1);
	QVERIFY(read("d.mp3", data).fingerprint != first);
}

void TestMedia::music()
{
	const QByteArray cover = TestFiles::encoded(TestFiles::picture(500, 500), "JPG");
	const QByteArray data  = TestFiles::flac({"TITLE=Lied", "ARTIST=K\xc3\xbcnstler", "ALBUM=Platte", "DATE=1999-05-01", "GENRE=Rock"}, cover);
	const MediaResult result = read("a.flac", data);

	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.codec, QString("flac"));
	QCOMPARE(result.durationMs, 10000);
	QCOMPARE(result.title, QString("Lied"));
	QCOMPARE(result.author, QString::fromUtf8("K\xc3\xbcnstler"));
	QCOMPARE(result.album, QString("Platte"));
	QCOMPARE(result.info, QString("1999, Rock"));
	QVERIFY(!result.previews.isEmpty());
	QCOMPARE(result.previews.constFirst().kind, MediaPreview::Thumb);

	// nobody needs the picture: the key says which one it is
	ReadOptions options;
	options.wantCover = [&](const QByteArray &key) { return key != result.coverKey; };
	const MediaResult second = MediaReader::read(mDir.filePath("a.flac"), FileType::GT_AUDIO, fixed(), [] { return false; }, options);
	QVERIFY(second.ok);
	QVERIFY(second.previews.isEmpty());
	QCOMPARE(second.coverKey, result.coverKey);

	const MediaResult damaged = read("b.flac", TestFiles::flac({"TITLE=x"}, "no picture"));
	QVERIFY(damaged.ok);
	QVERIFY(damaged.previews.isEmpty());
}

void TestMedia::texts_data()
{
	QTest::addColumn<QString>("name");
	QTest::addColumn<QByteArray>("data");
	QTest::addColumn<QString>("info");
	QTest::newRow("utf-8") << "a.txt" << QByteArray("Gr\xc3\xbc\xc3\x9f" "e\r\nZeile 2") << QString::fromUtf8("Gr\xc3\xbc\xc3\x9f" "e\nZeile 2");
	QTest::newRow("latin 1") << "a.nfo" << QByteArray("Gr\xfc\xdf" "e") << QString::fromUtf8("Gr\xc3\xbc\xc3\x9f" "e");
	QTest::newRow("empty") << "a.txt" << QByteArray() << QString();
	QTest::newRow("cut") << "a.txt" << QByteArray(4095, 'x') + "\xc3\xbc" << QString(1000, 'x');
	QTest::newRow("m3u") << "a.m3u" << QByteArray("#EXTM3U\nMusik\\eins.mp3\r\n/x/zwei.mp3\n") << QString("2 entry(s)\neins.mp3\nzwei.mp3");
	QTest::newRow("cue") << "a.cue" << QByteArray("PERFORMER \"A\"\nTITLE \"Platte\"\n  TRACK 01 AUDIO\n    TITLE \"Eins\"\n") << QString("1 entry(s)\nEins");
}

void TestMedia::texts()
{
	QFETCH(QString, name);
	QFETCH(QByteArray, data);
	QFETCH(QString, info);

	const MediaResult result = read(name, data);
	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.info, info);
	if(name.endsWith(".cue")) QCOMPARE(result.album, QString("Platte"));
}

void TestMedia::office()
{
	const MediaResult word = read("a.docx", TestFiles::zip({{"docProps/core.xml", "<c xmlns:dc='d'><dc:title>Brief</dc:title><dc:creator>Erika</dc:creator></c>"}, {"docProps/app.xml", "<Properties><Pages>3</Pages></Properties>"}}));
	QVERIFY2(word.ok, qPrintable(word.error));
	QCOMPARE(word.title, QString("Brief"));
	QCOMPARE(word.author, QString("Erika"));
	QCOMPARE(word.pages, 3);

	const MediaResult book = read("a.epub", TestFiles::zip({{"META-INF/container.xml", "<c><rootfile full-path='x/b.opf'/></c>"}, {"x/b.opf", "<p xmlns:dc='d'><dc:title>Buch</dc:title><dc:creator>A</dc:creator><dc:creator>B</dc:creator></p>"}}));
	QCOMPARE(book.title, QString("Buch"));
	QCOMPARE(book.author, QString("A, B"));
	QVERIFY(!read("b.odt", "nothing").ok);
}

void TestMedia::archives()
{
	const MediaResult zip = read("a.zip", TestFiles::zip({{"ordner/", ""}, {"ordner/a.txt", "x"}, {"b.txt", "y"}}));
	QVERIFY2(zip.ok, qPrintable(zip.error));
	QCOMPARE(zip.info, QString("2 file(s)\nordner/a.txt\nb.txt"));

	const auto header = [](const QByteArray &name, const QByteArray &size) { return (name.leftJustified(124, '\0') + size.rightJustified(11, '0') + QByteArray(1, '\0')).leftJustified(156, '\0') + ("0" + QByteArray(100, '\0') + "ustar").leftJustified(512 - 156, '\0'); };
	const MediaResult tar = read("a.tar", header("eins", "5") + QByteArray(512, 'x') + header("zwei", "0") + QByteArray(1024, '\0'));
	QVERIFY2(tar.ok, qPrintable(tar.error));
	QCOMPARE(tar.info, QString("2 file(s)\neins\nzwei"));
}

// Whatever is in the file, nothing may crash or take long
void TestMedia::damagedArchives()
{
	const QByteArray good = TestFiles::zip({{"docProps/core.xml", "<c><title>Brief</title></c>"}, {"b", "y"}});

	for(qsizetype i = 0; i < good.size(); i++) {
		QByteArray data = good;
		data[i] = '\xff';
		read("d.zip", data);
		read("d.docx", data);
		read("e.docx", good.left(i));
	}
}

void TestMedia::comics_data()
{
	QTest::addColumn<QString>("name");
	QTest::addColumn<QByteArray>("data");
	QTest::addColumn<QString>("codec");

	// page 1 is not the first one in the file, and has a shape of its own
	const QByteArray first = TestFiles::encoded(TestFiles::picture(300, 450), "JPG"), other = TestFiles::encoded(TestFiles::picture(450, 300), "PNG");
	const QList<QPair<QByteArray, QByteArray>> files = {{"__MACOSX/._page1.jpg", "x"}, {"ComicInfo.xml", "<x/>"}, {"page10.png", other}, {"Page2.jpg", first}, {"page 1000.png", other}, {"page03.png", other}};
	QList<QPair<QByteArray, QByteArray>>	   pages = files;
	pages.removeAt(4);

	QTest::newRow("zip") << "a.cbz" << TestFiles::zip(pages) << "cbz";
	QTest::newRow("rar 4") << "a.cbr" << TestFiles::rar4(pages) << "cbr";
	QTest::newRow("rar 5") << "b.cbr" << TestFiles::rar5(pages) << "cbr";
	QTest::newRow("zip with the wrong name") << "c.cbr" << TestFiles::zip(pages) << "cbz";
	QTest::newRow("rar with the wrong name") << "c.cbz" << TestFiles::rar5(pages) << "cbr";
	// names that are not only English, whatever language the system has
	const QString chapter = QString::fromUtf8("\u7b2c\u4e00\u8a71/"), bear = QString::fromUtf8("B\u00e4r ");
	QTest::newRow("rar 4, Japanese") << "e.cbr" << TestFiles::rar4({{TestFiles::rarName(chapter + "3.png"), other}, {TestFiles::rarName(chapter + "1.jpg"), first}, {TestFiles::rarName(chapter + "2.png"), other}}, 0x200) << "cbr";
	QTest::newRow("rar 4, umlauts") << "f.cbr" << TestFiles::rar4({{TestFiles::rarName(bear + "3.png"), other}, {TestFiles::rarName(bear + "1.jpg"), first}, {TestFiles::rarName(bear + "2.png"), other}}, 0x200) << "cbr";
	QTest::newRow("rar 4, old umlauts") << "g.cbr" << TestFiles::rar4({{"B\x84r 3.png", other}, {"B\x84r 1.jpg", first}, {"B\x84r 2.png", other}}) << "cbr";
	QTest::newRow("rar 5, Japanese") << "h.cbr" << TestFiles::rar5({{(chapter + "3.png").toUtf8(), other}, {(chapter + "1.jpg").toUtf8(), first}, {(chapter + "2.png").toUtf8(), other}}) << "cbr";
	// the first one of a solid file can be read alone, all pages have to be counted
	QTest::newRow("solid") << "d.cbr" << TestFiles::rar4({{"1.jpg", first}, {"2.png", other}, {"3.png", other}}, 0x10) << "cbr";
}

void TestMedia::comics()
{
	QFETCH(QString, name);
	QFETCH(QByteArray, data);
	QFETCH(QString, codec);

	const MediaResult result = read(name, data);
	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.type, FileType::GT_COMIC);
	QCOMPARE(result.codec, codec);
	QCOMPARE(result.pages, 3);
	QCOMPARE(result.width, 0);
	QCOMPARE(result.previews.size(), 2);
	QCOMPARE(result.previews.at(0).kind, MediaPreview::Thumb);
	QCOMPARE(result.previews.at(1).size, QSize(300, 450));
	QVERIFY(!result.fingerprint.isEmpty());
}

void TestMedia::comicPages()
{
	const auto first = [](const QStringList &names) { return names.value(ComicReader::pages(names).first); };

	QCOMPARE(first({"10.jpg", "9.jpg", "009a.jpg"}), QString("9.jpg"));
	QCOMPARE(first({"b/1.jpg", "a/2.jpg", "A/1.JPG"}), QString("A/1.JPG"));
	QCOMPARE(first({"x 2/1.jpg", "x/7.jpg"}), QString("x/7.jpg"));
	QCOMPARE(first({"x\\2.jpg", "x\\1.jpg"}), QString("x\\1.jpg"));
	QCOMPARE(first({"99999999999999999999999.jpg", "100000000000000000000000.jpg"}), QString("99999999999999999999999.jpg"));
	QCOMPARE(ComicReader::pages({"a.txt", ".b.jpg", "", "c.webp", "x/__MACOSX/d.jpg"}).count, 1);
	QCOMPARE(ComicReader::pages({}).first, -1);
}

void TestMedia::comicProblems()
{
	const QByteArray picture = TestFiles::encoded(TestFiles::picture(300, 450), "JPG");

	for(const QByteArray &data : {TestFiles::zip({{"a.txt", "x"}}), TestFiles::rar4({{"a.txt", "x"}}), TestFiles::rar5({{"a.txt", "x"}})}) {
		const MediaResult result = read("none.cbr", data);
		QVERIFY(!result.ok);
		QVERIFY2(result.error.contains("no pictures"), qPrintable(result.error));
	}

	QByteArray locked = TestFiles::zip({{"a.jpg", picture}});
	locked[locked.indexOf("PK\1\2") + 8] = 1;
	for(const QByteArray &data : {locked, TestFiles::rar4({{"a.jpg", picture}}, 0x04)}) {
		const MediaResult result = read("locked.cbr", data);
		QVERIFY(!result.ok);
		QVERIFY2(result.error.contains("password"), qPrintable(result.error));
	}

	QVERIFY(!read("none.cbz", "nothing").ok);
	QVERIFY(!read("broken.cbz", TestFiles::zip({{"a.jpg", "no picture"}})).ok);
	QVERIFY(!read("cut.cbz", TestFiles::zip({{"a.jpg", picture}}).chopped(200)).ok);
	// page 1 is there, but nobody knows how many there were
	const MediaResult cut = read("cut.cbr", TestFiles::rar5({{"a.jpg", picture}, {"b.jpg", picture}}).chopped(200));
	QVERIFY2(cut.ok, qPrintable(cut.error));
	QCOMPARE(cut.pages, 0);

	// cancelled: no error and no picture
	const QString path = mDir.filePath("stop.cbr");
	QVERIFY(TestFiles::write(path, TestFiles::rar5({{"a.jpg", picture}})));
	QVERIFY(!MediaReader::read(path, FileType::GT_COMIC, fixed(), [] { return true; }).ok);
}

// Without the helper process, that would take too long
void TestMedia::damagedComics()
{
	const QList<QPair<QByteArray, QByteArray>> files = {{"1.jpg", "abc"}, {"2.jpg", "def"}};

	for(const QByteArray &good : {TestFiles::rar4(files), TestFiles::rar4(files, 0x10), TestFiles::rar5(files)}) {
		QCOMPARE(ComicReader::unpackRar(good).pages, 2);
		QCOMPARE(ComicReader::unpackRar(good).first, QByteArray("abc"));
		for(qsizetype i = 0; i < good.size(); i++) {
			QByteArray data = good;
			data[i] = '\xff';
			ComicReader::unpackRar(data);
			ComicReader::unpackRar(good.left(i));
			for(QByteArray part : {data, good.left(i)}) {
				QBuffer buffer(&part);
				buffer.open(QIODevice::ReadOnly);
				ComicReader::excerptRar(&buffer, [] { return false; });
			}
		}
	}

	// a length that is 0 again beyond 64 bits must not go on for ever
	QByteArray	  endless = TestFiles::rar4({{"1.jpg", "abc"}, {"12345678.jpg", "def"}}, 0x110);
	const quint32 at	  = static_cast<quint32>(endless.indexOf("12345678")) - 32;
	endless.replace(at + 7, 4, TestFiles::number(0u - (32 + 12)));
	endless.replace(at + 32, 4, TestFiles::number(0xffffffff));
	endless.replace(at + 26, 2, TestFiles::word(4));
	QCOMPARE(ComicReader::unpackRar(endless).pages, 1);
}

// Only the headers and page 1 are read, so the size does not matter
void TestMedia::largeComics()
{
	class Counting : public QFile
	{
		public:
			using QFile::QFile;
			qint64 bytes = 0;

		protected:
			qint64 readData(char *data, qint64 size) override
			{
				const qint64 count = QFile::readData(data, size);
				bytes += qMax<qint64>(0, count);
				return count;
			}
	};
	const QByteArray first = TestFiles::encoded(TestFiles::picture(300, 450), "JPG"), other(20 * 1024 * 1024, 'x');
	const auto		 never = [] { return false; };
	const QList<QPair<QByteArray, QByteArray>> files = {{"3.jpg", other}, {"1.jpg", first}, {"2.jpg", other}};
	int number = 0;
	for(const QByteArray &data : {TestFiles::rar4(files), TestFiles::rar5(files)}) {
		const QString name = QString("large%1.cbr").arg(number++);
		QVERIFY(TestFiles::write(mDir.filePath(name), data));
		Counting file(mDir.filePath(name));
		QVERIFY(file.open(QIODevice::ReadOnly));
		const ComicReader::Excerpt excerpt = ComicReader::excerptRar(&file, never);
		QVERIFY(excerpt.complete);
		QCOMPARE(excerpt.pages, 3);
		QVERIFY(excerpt.data.size() < first.size() + 200);
		QVERIFY2(file.bytes < first.size() + 300 * 1024, qPrintable(QString::number(file.bytes)));
		QCOMPARE(ComicReader::unpackRar(excerpt.data).first, first);
		const MediaResult result = read(name, data);
		QVERIFY2(result.ok, qPrintable(result.error));
		QCOMPARE(result.pages, 3);
	}

	// A packed one (from the tests of libarchive, with another name): nothing may be missing at the end of the page
	QByteArray packed = QByteArray::fromBase64(
		"UmFyIRoHAQDz4YLrCwEFBwAGAQGAgIAAHE49RyYCAwvpAgSwCaSDAs1wynyABQEIdGVzdC5qcGcKAxOLV6xb+BitHsr0ZQEnZWBUH1V2Xb+Ukn"
		"HJz2WWWQxw2WWTGMWSE4ZCSSThkJCSSSQk45JJIQhJJCEJJJCSSEISEs21b3t9Mw6AfR0Drj+eup/3Qf732vfdea86X+gAQAEAyCCfn49vX08v"
		"Hv7uzr6uno5+Xk4+Lh4N/d3NrZ19bV1NPS0M/NzMrJyMfGxcTDwb+9vLu5uLe2tbSzsrGvrq2rqqmnpaSjoqGgn52cm5mXlpSTSyUjIR6FAfjo"
		"yKiYc6cNmoaEgoB+fHt6eHZ0c3Jxb21raWdlY2FfXVtZV1VTITf1/I/QJT6JTn+ESXRYowZ5YXajgppimUF+ZC0XadRjLDOMCoR/+glMZpCl9l"
		"UKxWVguLAZFoNy4HdeEGwA8xBIyCeZhWNAumoZbYN5uHg4Bgcg+uYROgpnYYDwNt6Hu9h1fQjfxYQI0YMecKHk0Jg2L44OY6HCIEqeGFFjtjQ/"
		"nxUIBsIQ0IhNIxnJAvJQAdd1ZRAwUEAA==");
	QBuffer	   packedFile(&packed);
	QVERIFY(packedFile.open(QIODevice::ReadOnly));
	const ComicReader::Excerpt page = ComicReader::excerptRar(&packedFile, never);
	QVERIFY(page.complete);
	QCOMPARE(page.pages, 1);
	QCOMPARE(ComicReader::unpackRar(packed).first.size(), 1200);
	QCOMPARE(ComicReader::unpackRar(page.data).first, ComicReader::unpackRar(packed).first);

	// a solid one needs what is in front of the page
	QByteArray solid = TestFiles::rar4({{"2.jpg", "abc"}, {"1.jpg", "def"}, {"3.jpg", other}}, 0x10);
	QBuffer	   buffer(&solid);
	QVERIFY(buffer.open(QIODevice::ReadOnly));
	const ComicReader::Excerpt needed = ComicReader::excerptRar(&buffer, never);
	QCOMPARE(needed.pages, 3);
	QVERIFY(needed.data.contains("abc") && needed.data.contains("def") && (needed.data.size() < 1000));

	// more than 1 GB, with a hole in the middle
	const QByteArray start = TestFiles::rar5({{"1.jpg", first}});
	const QByteArray head  = start.chopped(8);		// without the end
	const QString	 path  = mDir.filePath("huge.cbr");
	const auto		 vint  = [](quint64 value) {
		QByteArray data;
		for(; value > 127; value >>= 7) data += static_cast<char>(0x80 | (value & 0x7f));
		return data + static_cast<char>(value);
	};
	const quint64	 hole  = 5ULL * 1024 * 1024 * 1024;
	const QByteArray rest  = vint(2) + vint(2) + vint(hole) + vint(0) + vint(hole) + vint(0x20) + vint(0) + vint(0) + vint(5) + "2.jpg";
	const QByteArray block = vint(static_cast<quint64>(rest.size())) + rest;
	const QByteArray second = head + TestFiles::number(TestFiles::crc32(block)) + block;
	QFile huge(path);
	QVERIFY(huge.open(QIODevice::WriteOnly));
	huge.write(second);
#ifdef Q_OS_WIN
	DWORD done = 0;
	DeviceIoControl(reinterpret_cast<HANDLE>(_get_osfhandle(huge.handle())), FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &done, nullptr);
#endif
	if(!huge.resize(second.size() + static_cast<qint64>(hole))) QSKIP("no room for a large file");
	huge.close();
	const MediaResult result = MediaReader::read(path, FileType::GT_COMIC, fixed(), never);
	QFile::remove(path);
	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.pages, 2);
}

// Whoever waits for the memory must not hold the drive: the one that has the memory may be
// waiting for just that
void TestMedia::turnOnTheDrive()
{
	const QByteArray first = TestFiles::encoded(TestFiles::picture(300, 450), "JPG"), large(101 * 1024 * 1024, 'x');
	const auto		 never = [] { return false; };
	bool held = false, wrong = false;
	int	 asked = 0, turns = 0;
	ReadOptions options;
	options.begin = [&] { wrong = wrong || held; held = true; turns++; return true; };
	options.end	  = [&] { wrong = wrong || !held; held = false; };
	options.large = [&] { wrong = wrong || held; asked++; return true; };

	// a solid one that needs much, and one without its end
	for(const QByteArray &data : {TestFiles::rar4({{"2.jpg", large}, {"1.jpg", first}}, 0x10), TestFiles::rar4({{"1.jpg", first}, {"2.jpg", large}}).chopped(1000)}) {
		asked = turns = 0;
		QVERIFY(TestFiles::write(mDir.filePath("turn.cbr"), data));
		MediaReader::read(mDir.filePath("turn.cbr"), FileType::GT_COMIC, fixed(), never, options);
		QVERIFY(!wrong && !held);
		QVERIFY(asked > 0);
		QCOMPARE(turns, 2);
	}
	// cancelled while it waits: the turn is not given back twice
	options.large = [&] { wrong = wrong || held; return false; };
	QVERIFY(!MediaReader::read(mDir.filePath("turn.cbr"), FileType::GT_COMIC, fixed(), never, options).ok);
	QVERIFY(!wrong && !held);
	QFile::remove(mDir.filePath("turn.cbr"));
}

// A film of 20 GB that cannot be searched: it has pictures all the same, and nobody reads
// gigabytes for them
void TestMedia::withoutIndex()
{
	const auto number = [](quint64 value) { QByteArray data(8, 0); qToBigEndian(value, data.data()); return data; };
	const auto part	  = [&](const char *id, const QByteArray &data) {
		QByteArray size = number(static_cast<quint64>(data.size()));
		size[0] = 1;
		return QByteArray::fromHex(id) + size + data;
	};

	// always the same piece with one picture, only the time in it differs
	class Endless : public QIODevice
	{
		public:
			QByteArray start, piece;
			qint64	   pieces = 0, bytes = 0;
			int		   place  = 0;		// of the time
			qint64 size() const override { return start.size() + pieces * piece.size(); }

		protected:
			qint64 writeData(const char *, qint64) override { return -1; }
			qint64 readData(char *data, qint64 most) override
			{
				const qint64 from = pos(), count = qMax<qint64>(0, qMin(most, size() - from));
				for(qint64 done = 0; done < count;) {
					const qint64	 at	   = from + done - start.size();
					const QByteArray whole = (at < 0) ? start : piece;
					const qint64	 in	   = (at < 0) ? from + done : at % piece.size();
					const qint64	 some  = qMin(count - done, whole.size() - in);
					memcpy(data + done, whole.constData() + in, static_cast<size_t>(some));
					if(at >= 0) {
						QByteArray time(8, 0);
						qToBigEndian(static_cast<quint64>(at / piece.size() * 2000), time.data());
						for(int i = 0; i < 8; i++) if((place + i >= in) && (place + i < in + some)) data[done + place + i - in] = time.at(i);
					}
					done += some;
				}
				bytes += count;
				return count;
			}
	} film;
	const QByteArray picture = TestFiles::encoded(TestFiles::picture(640, 360), "JPG");
	const qint64	 seconds = 7200;
	double			 length	 = seconds * 1000.0;
	quint64			 bits	 = 0;
	memcpy(&bits, &length, 8);
	film.piece	= part("1f43b675", part("e7", number(0)) + part("a3", QByteArray::fromHex("81000080") + picture + QByteArray(5500000, 0)));
	film.place	= 4 + 8 + 1 + 8;
	film.pieces = seconds / 2;
	film.start	= part("1549a966", part("2ad7b1", number(1000000)) + part("4489", number(bits)) + part("4d80", "x") + part("5741", "x"))
				 + part("1654ae6b", part("ae", part("d7", number(1)) + part("73c5", number(1)) + part("83", number(1)) + part("86", "V_MJPEG") + part("e0", part("b0", number(640)) + part("ba", number(360)))));
	QByteArray all = number(static_cast<quint64>(film.start.size() + film.pieces * film.piece.size()));
	all[0]	   = 1;
	film.start = part("1a45dfa3", part("4282", "matroska")) + QByteArray::fromHex("18538067") + all + film.start;
	QVERIFY(film.open(QIODevice::ReadOnly | QIODevice::Unbuffered));
	QVERIFY(film.size() > 19000000000LL);

	MediaSettings settings;
	settings.framesPerVideo = 10;
	MediaResult result;
	int			steps = 0;
	VideoReader::read(&film, result, settings, [] { return false; }, {}, [&steps] { steps++; });
	QVERIFY2(result.ok, qPrintable(result.error));
	QVERIFY(result.previews.size() > 2);
	QVERIFY(steps >= result.previews.size() - 1);
	QVERIFY2(film.bytes < 250 * 1024 * 1024, qPrintable(QString::number(film.bytes)));

	// those that somebody has chosen are not replaced by others
	result = MediaResult();
	VideoReader::read(&film, result, settings, [] { return false; }, {3000000, 6000000});
	QVERIFY(!result.ok && result.previews.isEmpty() && !result.error.isEmpty());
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

// Qt would read them, and would be busy with this one for ever
void TestMedia::drawings()
{
	QByteArray bomb = "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"400\" height=\"400\"><defs><g id=\"a0\"><rect width=\"1\" height=\"1\"/></g>";
	for(int i = 1; i < 12; i++) bomb += "<g id=\"a" + QByteArray::number(i) + "\">" + ("<use xlink:href=\"#a" + QByteArray::number(i - 1) + "\"/>").repeated(10) + "</g>";
	bomb += "</defs><use xlink:href=\"#a11\"/></svg>";
	QElapsedTimer timer;
	timer.start();
	const MediaResult photo = read("bomb.jpg", bomb);
	QVERIFY(!photo.ok);
	QVERIFY(!photo.error.isEmpty());
	const MediaResult music = read("bomb.flac", TestFiles::flac({"TITLE=x"}, bomb));
	QVERIFY(music.ok);
	QVERIFY(music.previews.isEmpty());
	QVERIFY(MediaReader::decode(bomb).isNull());
	QVERIFY(timer.elapsed() < 5000);
}

void TestMedia::manyScans()
{
	QImage		 image = TestFiles::picture(1200, 800);
	QByteArray	 data;
	QBuffer		 buffer(&data);
	QImageWriter writer(&buffer, "jpg");
	writer.setProgressiveScanWrite(true);
	QVERIFY(buffer.open(QIODevice::WriteOnly) && writer.write(image));
	buffer.close();
	QVERIFY(read("progressive.jpg", data).ok);

	// a header for one more scan with nothing in it, again and again
	data.chop(2);
	data += QByteArray("\xff\xda\x00\x08\x01\x01\x00\x01\x05\x00", 10).repeated(20000) + "\xff\xd9";
	QVERIFY(!read("scans.jpg", data).ok);
}

void TestMedia::targa()
{
	// left red, right blue, from the bottom to the top
	const auto file = [](bool packed) {
		QByteArray data(18, '\0');
		data[2]	 = packed ? 10 : 2;
		data[12] = 100;
		data[14] = 80;
		data[16] = 24;
		for(int y = 0; y < 80; y++) {
			for(const QByteArray &color : {QByteArray("\x00\x00\xff", 3), QByteArray("\xff\x00\x00", 3)}) data += packed ? char(0x80 | 49) + color : color.repeated(50);
		}
		return data;
	};
	for(const bool packed : {false, true}) {
		const MediaResult result = read("a.tga", file(packed));
		QVERIFY2(result.ok, qPrintable(result.error));
		QCOMPARE(QSize(result.width, result.height), QSize(100, 80));
		const QImage image = QImage::fromData(result.previews.at(1).jpeg);
		QVERIFY(isNear(image.pixel(20, 40), qRgb(255, 0, 0)));
		QVERIFY(isNear(image.pixel(80, 40), qRgb(0, 0, 255)));
	}
	QVERIFY(!read("short.tga", file(false).left(10)).ok);
	QVERIFY(read("photo.tga", TestFiles::encoded(TestFiles::picture(300, 200), "JPG")).ok);		// only called so
}

// Without a header with the length: the picture is no music
void TestMedia::musicWithCover()
{
	const QByteArray frame = QByteArray("\xff\xfb\x90\xc4", 4) + QByteArray(413, '\0');		// 128 kbit/s, 44.1 kHz
	const QByteArray sound = frame.repeated(2297);		// 60 s
	const auto		 size  = [](qsizetype value) {
		QByteArray result;
		for(int shift = 21; shift >= 0; shift -= 7) result += static_cast<char>((value >> shift) & 0x7f);
		return result;
	};
	const QByteArray picture = QByteArray("\0image/jpeg\0\3\0", 14) + TestFiles::encoded(TestFiles::picture(300, 300), "JPG") + QByteArray(1500000, '\0');
	const QByteArray apic	 = "APIC" + size(picture.size()) + QByteArray(2, '\0') + picture;
	const MediaResult plain	 = read("plain.mp3", sound), cover = read("cover.mp3", QByteArray("ID3\4\0\0", 6) + size(apic.size()) + apic + sound);
	QVERIFY2(plain.ok && cover.ok, qPrintable(plain.error + cover.error));
	QVERIFY2(qAbs(plain.durationMs - 60000) < 1000, qPrintable(QString::number(plain.durationMs)));
	QVERIFY2(qAbs(cover.durationMs - 60000) < 1000, qPrintable(QString::number(cover.durationMs)));
	QVERIFY(!cover.previews.isEmpty());
}

// A recording without an index: there is no key frame behind most of the places
void TestMedia::oneKeyFrame()
{
	mSettings = MediaSettings();
	const QString path = QFINDTESTDATA("data/onekey.ts");
	QVERIFY(!path.isEmpty());
	const auto frames = [&](const ReadOptions &options) {
		QList<qint64>	  times;
		const MediaResult result = MediaReader::read(path, FileType::GT_VIDEO, fixed(), [] { return false; }, options);
		for(const MediaPreview &preview : result.previews) if(preview.kind == MediaPreview::Frame) times << preview.timeMs;
		return times;
	};
	QCOMPARE(frames({}).size(), mSettings.framesPerVideo);
	ReadOptions options;
	options.times = {1000, 3000};
	QCOMPARE(frames(options).size(), 2);
}

namespace {

// From some place on it delivers nothing
class Scratched : public QBuffer
{
	public:
		int failures = 0;
		qint64 good	 = 0;

	protected:
		qint64 readData(char *data, qint64 size) override
		{
			if(pos() + size <= good) return QBuffer::readData(data, size);
			failures++;
			return -1;
		}
};

} // namespace

void TestMedia::failingDrive()
{
	Scratched device;
	device.setData(TestFiles::dng(1200, 800));
	device.good = device.size();
	QVERIFY(device.open(QIODevice::ReadOnly | QIODevice::Unbuffered));
	MediaResult result;
	QVERIFY(RawReader::readEmbedded(&device, result, MediaSettings(), [] { return true; }).isNull());		// cancelled at once

	device.seek(0);
	device.good = 50;
	RawReader::readEmbedded(&device, result, MediaSettings(), [] { return false; });
	QVERIFY(device.failures > 0);		// it goes through the file that notices
}

void TestMedia::stopped()
{
	const QString path = mDir.filePath("large.jpg");
	QVERIFY(TestFiles::write(path, QByteArray(200 * 1024 * 1024, 'x')));
	int asked = 0;
	QVERIFY(!MediaReader::read(path, FileType::GT_IMAGE, fixed(), [&asked] { asked++; return true; }).ok);
	QVERIFY(asked > 0);
	QVERIFY(asked < 10);
}

// Exiv2 reads only the start of a RAW file, LibRaw knows the rest; and what is
// strange about archives and music
void TestMedia::unusual()
{
	const auto read = [this](const QString &name, const QByteArray &data, FileType::Generic type) {
		const QString file = mDir.filePath(name);
		TestFiles::write(file, data);
		return MediaReader::read(file, type, [](FileType::Generic) { return MediaSettings(); }, [] { return false; });
	};
	const auto header = [](const QByteArray &name, const QByteArray &size, char type) {
		QByteArray block = name.leftJustified(124, '\0') + size.leftJustified(32, '\0') + type;
		return block.leftJustified(257, '\0') + QByteArray("ustar\00000", 8).leftJustified(255, '\0');
	};
	const QByteArray longName = QByteArray(150, 'n') + ".txt";
	const QByteArray large	  = QByteArray("\x80\0\0\0\0\0\0\0\0\0\2\0", 12);		// 512
	const QByteArray tar = header("a.bin", large, '0') + QByteArray(512, 'x') + header("././@LongLink", "233", 'L') + longName.leftJustified(512, '\0') + header("cut", "0", '0') + header("c.txt", "0", '0') + QByteArray(1024, '\0');
	MediaResult result = read("special.tar", tar, FileType::GT_ARCHIVE);
	QVERIFY2(result.ok, qPrintable(result.error));
	QCOMPARE(result.info.section('\n', 1), "a.bin\n" + QString::fromLatin1(longName) + "\nc.txt");

	QCOMPARE(read("dos.nfo", "Gr\x81\xe1" "e \xb0\xb1\xb2\xdb", FileType::GT_TEXT).info, QString::fromUtf8("Grüße ░▒▓█"));
	QCOMPARE(read("win.txt", "\x84Gr\xf6\xdf" "e\x93 5 \x80", FileType::GT_TEXT).info, QString::fromUtf8("„Größe“ 5 €"));
	QCOMPARE(read("emoji.txt", "Hallo \xf0\x9f\x98\x80", FileType::GT_TEXT).info, QString::fromUtf8("Hallo 😀"));

	// something in front of the archive
	const QByteArray zip = TestFiles::zip({{QByteArray("a.txt"), QByteArray("x")}});
	QVERIFY(read("prefixed.zip", QByteArray(5000, 'M') + zip, FileType::GT_ARCHIVE).info.endsWith("a.txt"));

	// a picture that would need more than a gigabyte
	QImage huge(9000, 9000, QImage::Format_Mono);
	huge.fill(0);
	result = read("huge.flac", TestFiles::flac({"TITLE=x"}, TestFiles::encoded(huge, "PNG")), FileType::GT_AUDIO);
	QVERIFY(result.ok);
	QCOMPARE(result.title, "x");
	QVERIFY(result.previews.isEmpty());
}

// A header as telescopes write it, filled up to the size it must have
static QByteArray fitsHeader(const QByteArrayList &cards)
{
	QByteArray result;
	for(const QByteArray &card : cards) result += card.leftJustified(80, ' ', true);
	result += QByteArray("END").leftJustified(80, ' ');
	return result.leftJustified((result.size() + 2879) / 2880 * 2880, ' ');
}

static QByteArray fitsData(const QByteArray &data) { return data.leftJustified((data.size() + 2879) / 2880 * 2880, '\0'); }

// Dark sky with some noise and a few stars, behind a filter for each colour
static QByteArray fitsSky(int width, int height, const QByteArray &pattern, int planes = 1)
{
	QByteArray values;
	quint32	   random = 1;
	for(int plane = 0; plane < planes; plane++) {
		for(int y = 0; y < height; y++) {
			for(int x = 0; x < width; x++) {
				random = random * 1103515245 + 12345;
				const char colour = pattern.isEmpty() ? "RGB"[plane] : pattern.at((y % 2) * 2 + x % 2);
				int value = ((colour == 'G') ? 700 : (colour == 'R') ? 400 : 300) + static_cast<int>((random >> 16) % 40);
				if((y >= 16) && (y < 32) && (x >= 36) && (x < 52)) value += (colour == 'R') ? 20000 : 20;		// a red star
				values += TestFiles::bigEndian(static_cast<quint32>(value - 32768) & 0xffff, 2);
			}
		}
	}
	return fitsData(values);
}

void TestMedia::fits()
{
	QCOMPARE(FileType::fromFileName("Light_M 81.fit"), FileType::GT_RAWIMAGE);
	const QByteArrayList common = {"BZERO   =                32768 / offset", "BSCALE  =                    1", "OBJECT  = 'Barnard''s star' / name", "INSTRUME= 'Seestar S50'", "TELESCOP= 'Seestar S50'", "FILTER  = 'LP      '",
								   "EXPTIME =                  10. / seconds", "GAIN    =                   80", "CCD-TEMP=              22.4375", "FOCALLEN=                  250", "STACKCNT=                   16", "IMAGETYP= 'Light   '",
								   "RA      =             314.6926", "DEC     =             -44.3343", "SITELAT = '52 30 00'", "SITELONG=                 13.5", "DATE-OBS= '2024-05-18T20:27:35.542392'"};
	const auto header = [&common](const QByteArrayList &size, const QByteArrayList &more = {}) { return fitsHeader(QByteArrayList{"SIMPLE  =                    T", "BITPIX  =                   16"} + size + common + more); };
	const QByteArrayList flat = {"NAXIS   =                    2", "NAXIS1  =                  120", "NAXIS2  =                   80"};
	const auto large = [](const MediaResult &result) { return result.previews.isEmpty() ? QImage() : QImage::fromData(result.previews.constLast().jpeg); };
	// the sky is grey and not black, the star is where it belongs and red
	const auto check = [](const QImage &image, double scale) {
		const QColor sky  = image.copy(QRectF(70 * scale, 40 * scale, 40 * scale, 30 * scale).toRect()).scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).pixelColor(0, 0), star = image.pixelColor(static_cast<int>(44 * scale), static_cast<int>(24 * scale));
		return (sky.lightness() > 10) && (sky.lightness() < 90) && (qMax(sky.red(), qMax(sky.green(), sky.blue())) - qMin(sky.red(), qMin(sky.green(), sky.blue())) < 50) && (star.red() > 180) && (star.red() > star.blue() + 60) && (star.red() > star.green() + 60);
	};

	for(const char *pattern : {"RGGB", "GRBG", "BGGR", "GBRG"}) {
		const MediaResult result = read("a.fit", header(flat, {QByteArray("BAYERPAT= '") + pattern + "    '"}) + fitsSky(120, 80, pattern));
		QVERIFY2(result.ok, qPrintable(result.error));
		QCOMPARE(QSize(result.width, result.height), QSize(120, 80));
		QCOMPARE(large(result).size(), QSize(60, 40));
		QVERIFY2(check(large(result), 0.5), pattern);
	}
	const MediaResult result = read("a.fits", header(flat, {"BAYERPAT= 'RGGB    '"}) + fitsSky(120, 80, "RGGB"));
	QCOMPARE(result.type, FileType::GT_RAWIMAGE);
	QCOMPARE(result.codec, QString("fits"));
	QCOMPARE(result.title, QString("Barnard's star"));
	QCOMPARE(result.camera, QString("Seestar S50"));
	QCOMPARE(result.taken, QDateTime(QDate(2024, 5, 18), QTime(20, 27, 35), QTimeZone::UTC).toLocalTime().toString("yyyy-MM-ddTHH:mm:ss"));
	QCOMPARE(result.latitude.value_or(0.0), 52.5);
	QCOMPARE(result.longitude.value_or(0.0), 13.5);
	QCOMPARE(result.extra, (QMap<QString, QString>{{"exposure", "10"}, {"filter", "LP"}, {"focal", "250"}, {"frames", "16"}, {"frametype", "Light"}, {"gain", "80"}, {"temperature", "22.4"}, {"sky", QString::fromUtf8("20h 58m 46s, -44\xc2\xb0 20' 03\"")}}));

	// all colours are there, although it still names the pattern of the sensor
	const MediaResult stacked = read("a.fits", header({"NAXIS   =                    3", "NAXIS1  =                  120", "NAXIS2  =                   80", "NAXIS3  =                    3"}, {"BAYERPAT= 'RGGB    '", "ORIGIN  = 'DWARFLAB'"}) + fitsSky(120, 80, QByteArray(), 3));
	QVERIFY2(stacked.ok, qPrintable(stacked.error));
	QCOMPARE(large(stacked).size(), QSize(120, 80));
	QVERIFY(check(large(stacked), 1.0));
	QCOMPARE(stacked.taken, QString("2024-05-18T20:27:35"));		// theirs is that of the place

	// floating point with gaps, in the second part of the file
	QByteArray values;
	for(int i = 0; i < 100 * 50; i++) {
		const float value = (i == 0) ? std::numeric_limits<float>::quiet_NaN() : static_cast<float>(i % 100) / 100.0F;
		quint32		raw	  = 0;
		memcpy(&raw, &value, sizeof(raw));
		values += TestFiles::bigEndian(raw, 4);
	}
	const MediaResult real = read("a.fts", fitsHeader({"SIMPLE  =                    T", "BITPIX  =                    8", "NAXIS   =                    0", "OBJECT  = 'Test'"})
												  + fitsHeader({"XTENSION= 'IMAGE   '", "BITPIX  =                  -32", "NAXIS   =                    2", "NAXIS1  =                  100", "NAXIS2  =                   50", "PCOUNT  =                    0", "GCOUNT  =                    1"}) + fitsData(values));
	QVERIFY2(real.ok, qPrintable(real.error));
	QCOMPARE(real.title, QString("Test"));
	const QImage ramp = large(real);
	QVERIFY((qGray(ramp.pixel(5, 25)) < 60) && (qGray(ramp.pixel(95, 25)) > 200) && (qGray(ramp.pixel(50, 25)) > qGray(ramp.pixel(20, 25))));

	// a large bright disc is no star: its surface must not become all white
	values.clear();
	for(int y = 0; y < 100; y++) for(int x = 0; x < 100; x++) values += TestFiles::bigEndian(static_cast<quint32>((((x - 50) * (x - 50) + (y - 50) * (y - 50) < 900) ? 8000 + 200 * (x - 20) : 300) - 32768) & 0xffff, 2);
	const QImage moon = large(read("a.fits", header({"NAXIS   =                    2", "NAXIS1  =                  100", "NAXIS2  =                  100"}) + fitsData(values)));
	QVERIFY((qGray(moon.pixel(5, 5)) < 40) && (qGray(moon.pixel(75, 50)) > 220) && (qGray(moon.pixel(25, 50)) < qGray(moon.pixel(75, 50)) - 30));

	// a sports watch
	const MediaResult watch = read("run.fit", QByteArray("\x0e\x10\x43\x08\x78\x06\x00\x00.FIT", 12) + QByteArray(500, 'x'));
	QVERIFY(watch.ok && watch.notMedia && watch.previews.isEmpty());
}

void TestMedia::damagedFits()
{
	const QByteArray head = fitsHeader({"SIMPLE  =                    T", "BITPIX  =                   16", "NAXIS   =                    2", "NAXIS1  =                  120", "NAXIS2  =                   80", "BAYERPAT= 'RGGB    '"});
	const QByteArray good = head + fitsSky(120, 80, "RGGB");
	QVERIFY(read("a.fits", good).ok);
	for(const qsizetype size : {80, 500, 2880, 3000, 15000}) {
		const MediaResult result = read("a.fits", good.left(size));
		QVERIFY2(!result.ok && !result.error.isEmpty() && result.previews.isEmpty(), qPrintable(QString::number(size)));
	}
	const auto changed = [&good](const QByteArray &before, const QByteArray &after) {
		QByteArray data = good;
		return data.replace(data.indexOf(before), before.size(), after.rightJustified(before.size(), ' '));
	};
	for(const char *side : {"-5", "0", "999999999", "9223372036854775807", "x"}) QVERIFY2(!read("a.fits", changed("120", side).leftJustified(20000, '\0')).ok || (qstrlen(side) > 3), side);
	QVERIFY(!read("a.fits", changed("  16", "17")).ok);
	QVERIFY(!read("a.fits", fitsHeader({"SIMPLE  =                    T", "BITPIX  =                    8", "NAXIS   =                    0"})).ok);
	const MediaResult packed = read("a.fits", fitsHeader({"SIMPLE  =                    T", "BITPIX  =                    8", "NAXIS   =                    0"})
													+ fitsHeader({"XTENSION= 'BINTABLE'", "BITPIX  =                    8", "NAXIS   =                    2", "NAXIS1  =                    8", "NAXIS2  =                   10", "PCOUNT  =                  100", "GCOUNT  =                    1", "ZIMAGE  =                    T"}) + fitsData(QByteArray(180, 'x')));
	QVERIFY(!packed.ok && packed.error.contains("ompr"));

	// whatever is in it: no crash
	quint32 random = 7;
	for(int round = 0; round < 1500; round++) {
		QByteArray data = good;
		for(int i = 0; i < 6; i++) {
			random = random * 1103515245 + 12345;
			data[(random >> 8) % 480] = "0123456789-+.E' TX"[(random >> 4) % 18];
		}
		MediaResult result;
		FitsReader::read(data, result, MediaSettings(), [] { return false; });
	}
}

// Hardly any stars and a sky that is brighter on one side: still a dark picture
void TestMedia::fitsBrightSky()
{
	QByteArray values;
	for(int y = 0; y < 400; y++) {
		for(int x = 0; x < 400; x++) {
			const bool star = (qAbs(x - 200) < 3) && (qAbs(y - 200) < 3);
			values += TestFiles::bigEndian(static_cast<quint32>((star ? 65000 : 8000 + x * 5 + (x * 7 + y * 13) % 50) - 32768) & 0xffff, 2);
		}
	}
	const MediaResult result = read("a.fits", fitsHeader({"SIMPLE  =                    T", "BITPIX  =                   16", "NAXIS   =                    2", "NAXIS1  =                  400", "NAXIS2  =                  400", "BZERO   =                32768"}) + fitsData(values));
	QVERIFY2(result.ok, qPrintable(result.error));
	const QImage image = QImage::fromData(result.previews.constLast().jpeg);
	QVERIFY(qGray(image.pixel(200, 200)) > 200);
	QVERIFY((qGray(image.pixel(100, 100)) < 60) && (qGray(image.pixel(380, 100)) < 110));
}

// FFmpeg tells the colours of an AVI only once, and the pictures are taken after jumps
void TestMedia::filmWithPalette()
{
	const MediaResult result = read("moon.avi", TestFiles::paletteAvi(64, 48, 60, QByteArray("\x20\x40\xf0", 3)));
	QVERIFY2(result.ok, qPrintable(result.error));
	QVERIFY(result.previews.size() > 3);
	for(const MediaPreview &preview : result.previews) {
		const QImage image = QImage::fromData(preview.jpeg);
		const QColor right = image.pixelColor(image.width() * 3 / 4, image.height() / 2);
		QVERIFY(qGray(image.pixel(image.width() / 4, image.height() / 2)) < 30);
		const QString shown = QString("%1 %2: %3").arg(preview.kind).arg(preview.position).arg(right.name());
		QVERIFY2((right.red() > 200) && (right.green() < 110) && (right.blue() < 90), qPrintable(shown));
	}
}

// A page has no pixels, but a scan in it has: it is not blown up. Text and lines are sharp in any size.
void TestMedia::smallPictureInPdf()
{
	const QByteArray scan = "q 595 0 0 842 0 0 cm BI /W 100 /H 140 /BPC 8 /CS /G /F /AHx ID " + QByteArray(100 * 140, '\x40').toHex() + "> EI Q";
	MediaResult		 result = read("scan.pdf", TestFiles::pdf(1, 595, 842, QByteArray(), QByteArray(), scan));
	QVERIFY2(result.ok, qPrintable(result.error));
	QSize size = result.previews.constLast().size;
	QVERIFY2((qAbs(size.width() - 100) <= 2) && (qAbs(size.height() - 141) <= 2), qPrintable(QString("%1x%2").arg(size.width()).arg(size.height())));
	QCOMPARE(result.pageWidth, 210);

	result = read("both.pdf", TestFiles::pdf(1, 595, 842, QByteArray(), QByteArray(), scan + "\n1 0 0 rg 10 10 100 100 re f"));
	QVERIFY2(result.ok, qPrintable(result.error));
	size = result.previews.constLast().size;
	QCOMPARE(qMax(size.width(), size.height()), CatalogSettings::defaults(FileType::GT_DOCUMENT).previewSize);
}

void TestMedia::smallFilmIsNotEnlarged()
{
	const MediaResult result = read("small.avi", TestFiles::avi(120, 80, 40, 10));
	QVERIFY2(result.ok, qPrintable(result.error));
	for(const MediaPreview &preview : result.previews) QCOMPARE(preview.size, QSize(120, 80));
}

THUMBARIUM_TEST_MAIN(TestMedia)
#include "tst_media.moc"
