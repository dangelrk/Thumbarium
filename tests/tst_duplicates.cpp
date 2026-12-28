// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "albums.h"
#include "duplicates.h"
#include "filmtitle.h"
#include "series.h"

#include <QtTest>

using namespace Duplicates;

class TestDuplicates : public QObject
{
	Q_OBJECT

	private slots:
		void titles_data();
		void titles();
		void copies();
		void similarity();
		void levels();
		void groups();
		void lastOneDisappears();
		void bestCopy();
		void similarTitles();
		void episodes();
		void series();
		void naming();
		void partsStayApart_data();
		void partsStayApart();
		void onlyInTheLanguage();
		void albumNames();
		void albums();
};

static Film film(const QString &name, int minutes = 0, const QString &folder = "Movies")
{
	Film result;
	result.name		= name;
	result.folder	= folder;
	result.title	= FilmTitle::of(name);
	result.duration = minutes * 60000LL;
	return result;
}

// Two halves of a film or two episodes, as long as each other: never the same film
void TestDuplicates::partsStayApart_data()
{
	QTest::addColumn<QString>("one");
	QTest::addColumn<QString>("other");
	QTest::addColumn<QString>("pattern");
	for(const auto &[one, other, pattern] : {std::tuple<const char *, const char *, const char *>("Der.Film.German.XviD-CD1.avi", "Der.Film.German.XviD-CD2.avi", ""), {"Der.Film.1080p-Teil1.mkv", "Der.Film.1080p-Teil2.mkv", ""}, {"Der.Film.1080p-PartII.mkv", "Der.Film.1080p-PartIII.mkv", ""},
											 {"Show.720p-E01.mkv", "Show.720p-E02.mkv", ""}, {"Show.720p-S01E01E02.mkv", "Show.720p-S01E03E04.mkv", ""}, {"Show.720p-03.mkv", "Show.720p-04.mkv", ""}, {"Film.XviD-DVD1.avi", "Film.XviD-DVD2.avi", ""},
											 {"Show 720p [Folge 3].mkv", "Show 720p [Folge 4].mkv", ""}, {"Show x265 [S01E03].mkv", "Show x265 [S01E04].mkv", ""}, {"Show x265 [1x03].mkv", "Show x265 [1x04].mkv", ""}, {"Show x265 [03].mkv", "Show x265 [04].mkv", ""},
											 {"Film (CD1 XviD).avi", "Film (CD2 XviD).avi", ""},
											 {"Film.1080p-Part1of2.mkv", "Film.1080p-Part2of2.mkv", ""},
											 {"Film.XviD-CD1of2.avi", "Film.XviD-CD2of2.avi", ""},
											 {"Film (1. Teil, DivX).avi", "Film (2. Teil, DivX).avi", ""},
											 {"Film 1080p [1. Teil].mkv", "Film 1080p [2. Teil].mkv", ""},
											 {"Film.1080p-PartOne.mkv", "Film.1080p-PartTwo.mkv", ""},
											 {"Film x265 [Teil A].mkv", "Film x265 [Teil B].mkv", ""},
											 {"Show x265 [03v2].mkv", "Show x265 [04v2].mkv", ""},
											 {"Show x265 [03 - Name].mkv", "Show x265 [04 - Other].mkv", ""},
											 {"Show x265 [Folge #3].mkv", "Show x265 [Folge #4].mkv", ""},
											 {"Show.720p-E01a.mkv", "Show.720p-E01b.mkv", ""},
											 {"Show.720p-S2019E03.mkv", "Show.720p-S2019E04.mkv", ""},
											 {"One Piece x264 [1003].mkv", "One Piece x264 [1004].mkv", ""},
											 {"One.Piece.720p-1003.mkv", "One.Piece.720p-1004.mkv", ""},
											 {"Tatort (2019) - 1103 - Name.mkv", "Tatort (2019) - 1104 - Other.mkv", "{title} ({year}) {rest}"},
											 {"Show (2019) 03 Name.mkv", "Show (2019) 04 Other.mkv", "{title} ({year}) {rest}"},
											 {"Show (2019) 03. Name.mkv", "Show (2019) 04. Name.mkv", "{title} ({year}) {rest}"},
											 {"Der Schwarm (2023) - 1. Teil.mkv", "Der Schwarm (2023) - 2. Teil.mkv", "{title} ({year}) {rest}"},
											 {"Film (2004) Teil Eins.mkv", "Film (2004) Teil Zwei.mkv", "{title} ({year}) {rest}"},
											 {"Film (2004) CD1of2.avi", "Film (2004) CD2of2.avi", "{title} ({year}) {rest}"},
											 {"Film (2004) 1-2.avi", "Film (2004) 2-2.avi", "{title} ({year}) {rest}"},
											 {"Show (2019) Folge - 03.mkv", "Show (2019) Folge - 04.mkv", "{title} ({year}) {rest}"},
											 {"Show (2019) S01E03v2.mkv", "Show (2019) S01E04v2.mkv", "{title} ({year}) {rest}"},
											 {"Show (2019) 720p - 03.mkv", "Show (2019) 720p - 04.mkv", "{title} ({year}) {rest}"}, {"Film (Teil 1, DivX).avi", "Film (Teil 2, DivX).avi", ""}, {"Film (1 of 2, DivX).avi", "Film (2 of 2, DivX).avi", ""},
											 {"Nibelungen (2004) Teil 1.mkv", "Nibelungen (2004) Teil 2.mkv", "{title} ({year}) {rest}"}, {"Show (2019) - Folge 3.mkv", "Show (2019) - Folge 4.mkv", "{title} ({year}) {rest}"},
											 {"Show (2019) S01E03 720p.mkv", "Show (2019) S01E04 720p.mkv", "{title} ({year}) {rest}"}, {"Show (2019) - 03 - Name.mkv", "Show (2019) - 04 - Name.mkv", "{title} ({year}) {rest}"}, {"Show (2019) CD1.mkv", "Show (2019) CD2.mkv", "{title} ({year}) {rest}"}}) QTest::newRow(one) << one << other << pattern;
}

void TestDuplicates::partsStayApart()
{
	QFETCH(QString, one);
	QFETCH(QString, other);
	QFETCH(QString, pattern);
	const FilmNaming naming = pattern.isEmpty() ? FilmNaming() : FilmNaming({pattern}, {});
	Film a = film(one, 90), b = film(other, 90);
	a.title = FilmTitle::of(one, naming);
	b.title = FilmTitle::of(other, naming);
	QVERIFY2(!a.title.key.isEmpty(), qPrintable(a.title.key));
	QVERIFY2(compare(a, b) < Likely, qPrintable(a.title.key + " / " + b.title.key));

	// the same part in another copy is still found
	Film again = a;
	again.name = "x";
	QCOMPARE(compare(a, again), Certain);
	// and who made it is still left out
	QCOMPARE(FilmTitle::of("Der.Film.1080p-WHO.mkv").key, QString("der film"));
	QCOMPARE(FilmTitle::of("Der Film 1080p x264 [site.re].mkv").key, QString("der film"));
	QCOMPARE(FilmTitle::of("Der Film (25 fps, DivX).avi").key, QString("der film"));
	for(const char *name : {"Film 576p [DVD9].mkv", "Film x264 [720].mkv", "Film.x264-720.mkv", "Film E-AC3 5.1 720p.mkv", "Film 1080p [E-AC3 5.1].mkv"}) QCOMPARE(FilmTitle::of(name).key, QString("film"));
	const FilmNaming usual({"{title} ({year}) {rest}"}, {}), words({"{title} ({year}) {rest}"}, {"Teil 7"});
	for(const char *name : {"Film (2004) AC3 5.1 720p.mkv", "Film (2004) DVD9 576p.mkv", "Film (2004) DVD 5.1 x264.mkv", "Film (2004) 2 CDs.mkv", "Film (2004) 25 fps.mkv", "Film (2004) 720 x264.mkv"}) QCOMPARE(FilmTitle::of(name, usual).key, QString("film"));
	QCOMPARE(FilmTitle::of("Film (2004) Teil 7.mkv", words).key, QString("film"));		// as the user wants it
	QCOMPARE(FilmTitle::of("Show (2019) S01E03 5.1 720p.mkv", usual).key, FilmTitle::of("Show (2019) S01E03 1080p.mkv", usual).key);
}

// The better picture is no use without the language: nobody loses the only copy that has it
void TestDuplicates::onlyInTheLanguage()
{
	QList<Film> films = {film("Alien 1080p.mkv", 100), film("Alien 720p.mkv", 100)};
	films[0].width = 1920; films[0].height = 1080;
	films[1].width = 1280; films[1].height = 720;
	QCOMPARE(find(films).at(0).copies.at(1).unsure, false);
	films[0].foreign = true;
	const Group group = find(films).at(0);
	QCOMPARE(group.copies.at(0).film, 0);
	QCOMPARE(group.copies.at(1).unsure, true);
	films[1].foreign = true;
	QCOMPARE(find(films).at(0).copies.at(1).unsure, false);
}

static QStringList namesOf(const QList<Film> &films, const Group &group)
{
	QStringList result;
	for(const Copy &copy : group.copies) result << films.at(copy.film).name;
	return result;
}

void TestDuplicates::titles_data()
{
	QTest::addColumn<QString>("name");
	QTest::addColumn<QString>("key");
	QTest::addColumn<int>("year");

	QTest::newRow("tags") << "Alien AC3 1080p x265.mkv" << "alien" << 0;
	QTest::newRow("sequel") << "Alien 3 AC3 1080p.mkv" << "alien 3" << 0;
	QTest::newRow("and") << "Fast & Furious 8.mkv" << "fast und furious 8" << 0;
	QTest::newRow("and 2") << "Fast and Furious 8 AC3.mkv" << "fast und furious 8" << 0;
	QTest::newRow("roman") << "Rocky II AC3.avi" << "rocky 2" << 0;
	QTest::newRow("first") << "Arthur 1 - Kein Kind.mkv" << "arthur kein kind" << 0;
	QTest::newRow("umlaut") << QString::fromUtf8("Gl\u00e4ubige.mkv") << "glaeubige" << 0;
	QTest::newRow("umlaut, macOS") << QString::fromUtf8("Gla\u0308ubige.mkv") << "glaeubige" << 0;
	QTest::newRow("part of a word") << QString::fromUtf8("Der J\u00e4ger AC3.mkv") << "der jaeger" << 0;
	QTest::newRow("year") << QString::fromUtf8("3 Engel f\u00fcr Charlie (2019) AC3 1080p.mkv") << "3 engel fuer charlie" << 2019;
	QTest::newRow("year alone") << "1984 AC3 1080p.mkv" << "1984" << 0;
	QTest::newRow("year in front") << "2001 Maniacs UNCUT AC3 1080p.mkv" << "2001 maniacs" << 0;
	QTest::newRow("future") << "Blade Runner 2049 AC3.mkv" << "blade runner 2049" << 0;
	QTest::newRow("DC") << "DC League of Super-Pets AC3 1080p.mkv" << "dc league of super pets" << 0;
	QTest::newRow("scene") << "Der.Film.2018.German.DL.1080p.BluRay.x265-WHO.mkv" << "der film" << 2018;
	QTest::newRow("hyphen") << "The.X-Men.mkv" << "the 10 men" << 0;
	QTest::newRow("only tags") << "AI AC3 1080p.mkv" << "ai" << 0;
	QTest::newRow("episode") << "S01E02.mkv" << "" << 0;
	QTest::newRow("episode 2") << "1x02 720p.mkv" << "" << 0;
	QTest::newRow("episode 3") << "title01.mkv" << "" << 0;
	QTest::newRow("half") << "Der Film - Teil 1 AC3.mkv" << "der film teil 1" << 0;
	QTest::newRow("without p") << "The lost Future AC3 720.mkv" << "the lost future" << 0;
	QTest::newRow("one letter") << "X AC3 1080p.mkv" << "x" << 0;
	QTest::newRow("Japanese") << QString::fromUtf8("\u304c\u3093 1080p.mkv") << QString::fromUtf8("\u304c\u3093").normalized(QString::NormalizationForm_KD) << 0;
	// words that are tags elsewhere
	for(const auto &[name, key] : {std::pair<const char *, const char *>("The Good German AC3.mkv", "the good german"), {"Johnny English AC3 1080p.mkv", "johnny english"}, {"A Complete Unknown 1080p.mkv", "a complete unknown"}, {"Pal Joey.avi", "pal joey"}, {"Washington DC AC3.mkv", "washington dc"},
									 {"M3GAN 2.0 AC3 1080p.mkv", "m3gan 2 0"}, {"The Rip 1080p.mkv", "the rip"}, {"The Final Cut AC3.mkv", "the final cut"}, {"Der Film GERMAN AC3.mkv", "der film"}, {"Der Film AC3 German 5.1.mkv", "der film"},
									 {"Saw III CUT AC3.mkv", "saw 3"}, {"Saw IV CUT AC3.mkv", "saw 4"}, {"Rocky II JAPAN FASSUNG.mkv", "rocky 2"}, {"Film 720p x265 [Teil 2].mkv", "film teil 2"}, {"Movie 43.mkv", "movie 43"}, {"10.000 BC.mkv", "10 000 bc"},
									 // from cameras and disks
									 {"IMG_0001.MOV", ""}, {"MVI_0001.MOV", ""}, {"DSC_0012.MOV", ""}, {"GOPR0001.MP4", ""}, {"GH010001.MP4", ""}, {"C0001.MP4", ""}, {"P1010001.MOV", ""}, {"VID_20200101_120000.mp4", ""}, {"2020-12-24 18.30.00.mp4", ""}, {"VTS_01_1.VOB", ""},
									 {"VIDEO_TS.VOB", ""}, {"00001.m2ts", ""}, {"sample.mkv", ""}, {"trailer.mp4", ""}}) QTest::newRow(name) << name << key << 0;
	QTest::newRow("year in brackets") << "Film 720p x265 [1992].mkv" << "film" << 1992;
	QTest::newRow("nothing") << ".mkv" << "mkv" << 0;
}

void TestDuplicates::titles()
{
	QFETCH(QString, name);
	QFETCH(QString, key);
	QFETCH(int, year);

	const FilmTitle title = FilmTitle::of(name);
	QCOMPARE(title.key, key);
	QCOMPARE(title.year, year);
}

void TestDuplicates::copies()
{
	const auto marks = [](const char *name) { return FilmTitle::names(FilmTitle::of(name).marks).join(", "); };
	QCOMPARE(marks("DC League of Super-Pets AC3.mkv"), QString());
	QCOMPARE(marks("Uncut Gems AC3.mkv"), QString());
	QCOMPARE(FilmTitle::of("Uncut Gems UNCUT AC3.mkv").key, QString("uncut gems"));
	QCOMPARE(marks("Terminator 2 DC AC3 720p.mkv"), QString("Director's Cut"));
	QCOMPARE(marks("Terminator.2.Directors.Cut.German.720p.x264-WHO.mkv"), QString("Director's Cut"));
	QCOMPARE(marks("Kalifornia UNRATED OPEN MATTE AC3 1080p.mkv"), QString("Unrated, Open Matte"));
	QCOMPARE(marks("X Open-Matte Extended Edition.mkv"), QString("Extended, Open Matte"));
	QCOMPARE(marks("X RM AC3.mkv"), marks("X Remastered.mkv"));
	QCOMPARE(marks("Asterix 3DHSBS AC3 1080p.mkv"), QString("3D"));
	QCOMPARE(marks("Sully LD 720p.mkv"), QString("Line Dubbed"));
	QCOMPARE(marks("X TVRIP AC3.mkv"), QString("TV/Rip"));
	QCOMPARE(marks("X CUT AC3.mkv"), QString("Cut"));
	for(const auto &[name, mark] : {std::pair<const char *, const char *>("Police Story 2 UC AC3 1080p.mkv", "Uncut"), {"Der Perser KF AC3.mkv", "Theatrical"}, {"Showgirls OM AC3.mkv", "Open Matte"}, {"Peter Pan SE AC3.mkv", "Special Edition"},
									{"The Asphyx LANGFASSUNG AC3.mkv", "Extended"}, {"Das Boot FULL UNCUT AC3.mkv", "Uncut"}, {"Kill Bill Vol.1 JAPAN FASSUNG AC3.mkv", "Other version"}, {"Die Bestie US-CUT AC3.mkv", "Other version"},
									{"Needful Things US-TV-FASSUNG AC3.mkv", "Other version"}, {"G.I.Joe EXTENDED ACTION CUT AC3.mkv", "Extended, Other version"}, {"Kong - Skull Island HSBS AC3.mkv", "3D"}, {"THE FINAL MASTER.mkv", ""}, {"Die Uc Se.mkv", ""}}) QCOMPARE(marks(name), QString(mark));
	QCOMPARE(FilmTitle::of("Kill Bill Vol.1 JAPAN FASSUNG AC3.mkv").key, QString("kill bill vol 1"));
	QCOMPARE(FilmTitle::of("Corpse Art UNCUT DOKU AC3.mkv").key, QString("corpse art doku"));		// about the film
	QCOMPARE(FilmTitle::of("Charlotte's Web AC3.mkv").key, QString("charlottes web"));
	QCOMPARE(FilmTitle::of("The.Show.S02E02.German.1080p.WEB.H264-WHO[site.re].mkv").key, QString("the show s02e02"));
	QCOMPARE(FilmTitle::of("the.show.s02e02.1080p.web.h264-who.mkv").key, QString("the show s02e02"));
	QCOMPARE(FilmTitle::of("Red Nights AC3 (Kopie 1).mkv").key, QString("red nights"));
	QCOMPARE(FilmTitle::of("Red Nights AC3 1080p-Kopieren(1).mkv").key, QString("red nights"));
	QCOMPARE(FilmTitle::of("House III - Horror House UNCUT RM (UT) AC3 1080p.mkv").key, FilmTitle::of("House III - Horror House.mkv").key);		// subtitles
	QCOMPARE(FilmTitle::searched("uc"), static_cast<int>(FilmTitle::Uncut));
	QCOMPARE(FilmTitle::searched("us cut"), 0);
	QCOMPARE(marks("A Trip to the Moon AC3.mkv"), QString());
	QCOMPARE(FilmTitle::searched("open.matte"), static_cast<int>(FilmTitle::OpenMatte));
	QCOMPARE(FilmTitle::searched("dc"), static_cast<int>(FilmTitle::DirectorsCut));
	QCOMPARE(FilmTitle::searched("director's cut"), static_cast<int>(FilmTitle::DirectorsCut));
	QCOMPARE(FilmTitle::searched("uncut extended"), FilmTitle::Uncut | FilmTitle::Extended);
	QCOMPARE(FilmTitle::searched("tv/rip"), static_cast<int>(FilmTitle::Recorded));
	for(const char *text : {"", "alien", "alien uncut", "1080p", "ac3", "x"}) QCOMPARE(FilmTitle::searched(text), 0);
	QVERIFY(FilmTitle::of("Der Pate CD2.avi").part == 2);
	QCOMPARE(FilmTitle::of("Der Pate CD2.avi").key, QString("der pate"));
	QCOMPARE(FilmTitle::of("X DTS 720p x265.mkv").audio, QString("dts"));
	QCOMPARE(FilmTitle::of("X DTS 720p x265.mkv").codec, QString("hevc"));
	QCOMPARE(FilmTitle::of("X DTS 720p x265.mkv").lines, 720);
}

void TestDuplicates::similarity()
{
	QCOMPARE(FilmTitle::similarity("alien", "alien"), 1.0);
	QVERIFY(FilmTitle::similarity("schweigen der laemmer", "schweigen der lemmer") > 0.9);
	QCOMPARE(FilmTitle::similarity("rocky 2", "rocky 3"), 0.0);
	QCOMPARE(FilmTitle::similarity("nonstop nonsens t01", "nonstop nonsens t02"), 0.0);
	QCOMPARE(FilmTitle::similarity("ranch s01e02", "ranch s02e01"), 0.0);
	QCOMPARE(FilmTitle::similarity("", "a"), 0.0);
}

void TestDuplicates::levels()
{
	const auto level = [](const Film &a, const Film &b) {
		const QList<Group> groups = find({a, b});
		return groups.isEmpty() ? Different : groups.constFirst().level;
	};

	QCOMPARE(level(film("Alien.mkv", 117), film("Alien 720p.avi", 116)), Certain);
	QCOMPARE(level(film("Alien.mkv", 117), film("Alien.avi", 112)), Certain);			// PAL
	QCOMPARE(level(film("Alien.mkv", 117), film("Alien DC.mkv", 137)), Possible);
	QCOMPARE(level(film("Alien.mkv", 117), film("Alien.avi")), Likely);
	QCOMPARE(level(film("Alien.mkv", 117), film("Alien UNCUT.mkv", 117)), Certain);
	QCOMPARE(level(film("Alien.mkv", 117), film("Alien UNCUT.mkv", 118)), Possible);		// one minute more
	QCOMPARE(level(film("Alien.mkv", 100), film("Alien UNCUT.mkv", 104)), Possible);		// not PAL
	QCOMPARE(level(film("Alien.mkv"), film("Alien CD1.mkv")), Possible);
	QCOMPARE(level(film("Alien.mkv"), film("Alien UNCUT.mkv")), Possible);
	QCOMPARE(level(film("Alien.mkv"), film("Alien OPEN MATTE.mkv")), Likely);
	QCOMPARE(level(film("Alien (1979).mkv", 117), film("Alien.avi", 117)), Likely);
	QCOMPARE(level(film("Kin 2018.mkv", 100), film("Kin 1999.avi", 80)), Different);
	QCOMPARE(level(film("Kin 2018.mkv", 100), film("Kin 2019.avi", 100)), Possible);
	QCOMPARE(level(film("Alien.mkv", 117), film("Alien 3.mkv", 117)), Different);
	QCOMPARE(level(film("Asterix.mkv", 90), film("Asterix 3D.mkv", 90)), Different);
	QCOMPARE(level(film("Der Pate CD1.avi", 80), film("Der Pate CD2.avi", 80)), Different);
	QCOMPARE(level(film("S01E01.mkv", 45), film("S01E01.mkv", 45)), Different);

	Film a = film("Alien.mkv", 117), b = film("unknown.mkv", 117);
	a.fingerprint = b.fingerprint = "x";
	a.size = b.size = 1000;
	QCOMPARE(level(a, b), Same);
	b.size = 1001;
	QCOMPARE(level(a, b), Different);
}

void TestDuplicates::groups()
{
	const QList<Film>  films  = {film("Alien AC3 720p.mkv", 117), film("Alien 3.mkv", 114), film("Der Pate CD1.avi", 80), film("Alien UNCUT AC3 1080p x265.mkv", 117), film("Der Pate CD2.avi", 90), film("Der Pate.mkv", 170), film("Allein.mkv", 90)};
	const QList<Group> groups = find(films);
	QCOMPARE(groups.size(), 2);
	QCOMPARE(namesOf(films, groups.at(0)), QStringList({"Alien UNCUT AC3 1080p x265.mkv", "Alien AC3 720p.mkv"}));
	QCOMPARE(groups.at(0).title, QString("Alien"));
	QCOMPARE(groups.at(1).copies.size(), 3);		// both halves belong to the whole one
	QCOMPARE(groups.at(1).level, Possible);
	// numbered files of two series, but a film may have a number for a name
	QVERIFY(FilmTitle::of("101.mkv").isNumber() && !FilmTitle::of("1984.mkv").isNumber() && !FilmTitle::of("S01E02.mkv").isNumber());
	const auto in = [](const QString &name, const QString &folder) { return film(name, 45, folder); };
	QList<Film> episodes = {in("101.mkv", "a"), in("101.mkv", "b")};
	QCOMPARE(find(episodes).size(), 1);
	episodes[0].episode = true;
	QVERIFY(find(episodes).isEmpty());
	QCOMPARE(find({in("300.mkv", "a"), in("Alien.mkv", "a"), in("300 720p.mkv", "b"), in("1984.mkv", "b")}).size(), 1);
	QVERIFY(find({}).isEmpty());
	QVERIFY(find(films, true, {}, [] { return true; }).isEmpty());
}

// Any three of four are gone
void TestDuplicates::lastOneDisappears()
{
	// marked as different: also a third one does not bring them together
	const QList<Film> draculas = {film("Dracula.mkv"), film("Dracula AC3.mkv"), film("Dracula 720p.mkv")};
	QCOMPARE(find(draculas).constFirst().copies.size(), 3);
	QCOMPARE(find(draculas, false, {{0, 1}}).size(), 1);
	QCOMPARE(find(draculas, false, {{0, 1}}).constFirst().copies.size(), 2);
	QVERIFY(find(draculas, false, {{0, 1}, {1, 2}, {0, 2}}).isEmpty());

	// the pair that fits best stays, whoever comes first
	const QList<Film> things = {film("The Thing.mkv", 127), film("The Thing.avi", 103), film("The Thing 720p.mkv", 103)};
	const QList<Group> rest = find(things, false, {{0, 1}});
	QCOMPARE(rest.size(), 1);
	QCOMPARE(rest.constFirst().level, Certain);
	QList<Film> equal = {film("a.mkv"), film("b.mkv"), film("c.mkv")};
	for(Film &one : equal) one.fingerprint = "x";
	QCOMPARE(find(equal, false, {{0, 1}, {0, 2}}).size(), 1);
	QCOMPARE(find(equal, false, {{0, 1}, {0, 2}}).constFirst().copies.size(), 2);
	// many of them take no time
	QList<Film> all;
	Pairs		different;
	for(int i = 0; i < 400; i++) all << film("Dracula.mkv");
	for(int i = 0; i < 400; i++) for(int k = i + 1; k < 400; k++) different << std::pair<qsizetype, qsizetype>(i, k);
	QElapsedTimer timer;
	timer.start();
	QVERIFY(find(all, false, different).isEmpty());
	QVERIFY2(timer.elapsed() < 1500, qPrintable(QString::number(timer.elapsed())));

	const QList<Film> four = {film("Alien.mkv", 117), film("Alien 720p.mkv", 117), film("Alien 1080p.mkv", 117), film("Alien.avi", 117)};
	QCOMPARE(find(four).constFirst().copies.size(), 4);
	for(qsizetype i = 0; i < four.size(); i++) QVERIFY(find({four.at(i)}).isEmpty());
	QCOMPARE(find(four.mid(2)).constFirst().copies.size(), 2);
}

void TestDuplicates::bestCopy()
{
	// the first one is better
	const QList<std::pair<QString, QString>> pairs = {{"X AC3 1080p x265.mkv", "X AC3 1080p.mkv"}, {"X AC3 1080p.mkv", "X AC3 720p.mkv"}, {"X AC3 720p.mkv", "X AC3.mkv"}, {"X AC3 1080p.mkv", "X MP3 1080p.mkv"},
		{"X AAC 1080p.mkv", "X MP3 1080p.mkv"}, {"X UNCUT AC3 720p.mkv", "X AC3 1080p.mkv"}, {"X RM AC3 1080p.mkv", "X AC3 1080p.mkv"}, {"X AC3 720p.mkv", "X LD 1080p x265.mkv"}, {"X AC3 1080p.mkv", "X CUT AC3 1080p.mkv"},
		{"X AC3 720p.mkv", "X HDTV AC3 1080p x265.mkv"}, {"X AC3.mkv", "X TVRIP AC3 1080p.mkv"}, {"X AC3 720p.mkv", "X DVD AC3.mkv"}, {"X AC3.mkv", "X AC3.mp4"}, {"X AC3.mp4", "X AC3.avi"}, {"X AC3.mkv", "X AC3 1080p (incomplete).mkv"}};
	for(const auto &pair : pairs) {
		const QList<Film> films = {film(pair.second), film(pair.first)};
		const QList<Group> groups = find(films);
		QVERIFY2(groups.size() == 1, qPrintable(pair.first));
		QVERIFY2(groups.constFirst().copies.constFirst().film == 1, qPrintable(pair.first + " / " + pair.second));
	}

	// what is really in it, if both are equally long
	const auto picture = [](const QString &name, int width, int height, int minutes) {
		Film result = film(name, minutes);
		result.width  = width;
		result.height = height;
		return result;
	};
	for(const char *name : {"Film BDRip.mkv", "Film WEBRip.mkv", "Film.mkv"}) {
		for(const char *other : {"Film.avi", "Film Remastered.avi", "Film UNCUT.avi"}) {
			const Group group = find({picture(other, 640, 360, 100), picture(name, 1920, 800, 100)}).constFirst();
			QCOMPARE(group.copies.constFirst().film, 1);
			QVERIFY(!group.copies.at(1).unsure);
		}
	}
	// nothing is selected that has a better picture, or that nobody has looked into
	QVERIFY(find({picture("Film.avi", 640, 360, 100), picture("Film HDTV.mkv", 1920, 1080, 100)}).constFirst().copies.at(1).unsure);
	QVERIFY(find({picture("Film.avi", 640, 360, 100), film("Film.mkv")}).constFirst().copies.at(1).unsure);
	QCOMPARE(find({film("Film CD1.mkv"), film("Film.avi")}).constFirst().copies.constFirst().film, 1);
	QCOMPARE(find({picture("Film upscaled 4k.mkv", 3840, 2160, 100), picture("Film.mkv", 1920, 1080, 100)}).constFirst().copies.constFirst().film, 1);

	// what is in the file counts more than its name
	Film a = film("X 1080p.mkv"), b = film("X 720p.mkv");
	a.width = 1280;	a.height = 536;
	b.width = 1920;	b.height = 800;
	QCOMPARE(find({a, b}).constFirst().copies.constFirst().film, 1);
	QCOMPARE(find({film("X 1080p.mkv", 0, "preview"), film("X.mkv")}).constFirst().copies.constFirst().film, 1);
	a.failed = false;
	b.failed = true;
	QCOMPARE(find({a, b}).constFirst().copies.constFirst().film, 0);
}

void TestDuplicates::similarTitles()
{
	const QList<Film> films = {film(QString::fromUtf8("Das Schweigen der L\u00e4mmer.mkv"), 118), film("Das Schweigen der Lemmer.avi", 118)};
	QVERIFY(find(films).isEmpty());
	QCOMPARE(find(films, true).size(), 1);
	QCOMPARE(find(films, true).constFirst().level, Possible);

	QCOMPARE(alike({"das schweigen der laemmer", "das schweigen der lemmer", "das boot"}).size(), 2);

	// each is like the next one, but the first is not like the last
	const QList<Film> chain = {film("Film abcdefghijkl.mkv"), film("Film abcdefghijky.mkv"), film("Film abcdefghijzy.mkv")};
	const QList<Group> groups = find(chain, true);
	QCOMPARE(groups.size(), 1);
	QCOMPARE(groups.constFirst().copies.size(), 2);

	QList<Film> episodes;
	for(int i = 0; i < 28; i++) episodes << film(QString("Nonstop Nonsens t%1.mkv").arg(i, 2, 10, QChar('0')));
	QVERIFY(find(episodes, true).isEmpty());
}

void TestDuplicates::episodes()
{
	const auto names = [](const QString &file, const QString &folder = QString()) {
		QStringList		 result;
		const QList<int> list = Series::episodesOf(file, Series::seasonOf(folder));
		for(int episode : list) result << Series::nameOf(episode);
		return result.join('+');
	};
	QCOMPARE(names("American.Dad.S04E15.German.AC3D.DL.720p.HDTV.x265-FuN.mkv"), QString("S04E15"));
	QCOMPARE(names("X S01E01E02.mkv"), QString("S01E01+S01E02"));
	QCOMPARE(names("X S01E01-02.mkv"), QString("S01E01+S01E02"));
	QCOMPARE(names("X.S01E01-720p.mkv"), QString("S01E01"));
	QCOMPARE(names("PSI Factor - 3x06 - Maskenball.avi", "S03"), QString("S03E06"));
	QCOMPARE(names("716.mkv", "S7"), QString("S07E16"));
	QCOMPARE(names("1201.mkv"), QString("S12E01"));
	QCOMPARE(names("23.mkv"), QString("E23"));
	QCOMPARE(names("023.mkv"), QString("E23"));
	QCOMPARE(names("23 - Titel.mkv", "Staffel 2"), QString("S02E23"));
	QCOMPARE(names("Alfred - E34 - Der Schatz.avi"), QString("E34"));
	QCOMPARE(names("detektiv.conan.e0063.1080p.mkv"), QString("E63"));
	QCOMPARE(names("0101-02-Airwolf.mkv", "S1"), QString("S01E01+S01E02"));
	QCOMPARE(names("0203-Fluch.mkv", "S2"), QString("S02E03"));
	QCOMPARE(names("0203-Fluch.mkv"), QString("E203"));
	QCOMPARE(names("1-01_02 Gehirn.avi", "S1"), QString("S01E01+S01E02"));
	QCOMPARE(names("3-02 Unter Verdacht.avi", "S3"), QString("S03E02"));
	QCOMPARE(names("X S01EP01.mkv"), QString("S01E01"));
	QCOMPARE(names("01.mkv", "2. Staffel"), QString("S02E01"));
	QCOMPARE(names("01.mkv", "X - Staffel 2"), QString("S02E01"));
	QCOMPARE(names("01.mkv", "Animaniacs.S2.Complete.GERMAN"), QString("S02E01"));
	QCOMPARE(names("X Staffel 2 Folge 1.mkv"), QString("S02E01"));
	QCOMPARE(names("X S01E01-E03.mkv"), QString("S01E01+S01E02+S01E03"));
	QCOMPARE(names("X 1x01-02.mkv"), QString("S01E01+S01E02"));
	for(const char *name : {"X S01E01+E02.mkv", "X S01E01 E02.mkv", "X S01E01_E02.mkv", "X S01E01 & E02.mkv", "X S01E01-S01E02.mkv", "X.S01E01-02.mkv"}) QCOMPARE(names(name), QString("S01E01+S01E02"));
	QCOMPARE(names("X S01E01 - 12 Monkeys.mkv"), QString("S01E01"));
	for(const char *name : {"X S01E05-10bit.mkv", "X S01E05_10bit_x265.mkv", "X S01E05-06bit.mkv", "X S01E05-08.03.2019.mkv", "X S01E05-06.03.2019.mkv", "X_S01E05_12 Monkeys.mkv"}) QCOMPARE(names(name), QString("S01E05"));
	QCOMPARE(names("Miss Marple_S02E05_16 Uhr 50 ab Paddington (1).mkv"), QString("S02E05"));
	QCOMPARE(names("X 1x01-1x03.mkv"), QString("S01E01+S01E02+S01E03"));
	QCOMPARE(names("01-02 Pilot.mkv", "Staffel 1"), QString("S01E01+S01E02"));
	QCOMPARE(names("03-04 Foo.mkv", "Staffel 1"), QString("S01E03+S01E04"));
	QCOMPARE(names("1-02 Foo.mkv", "S1"), QString("S01E02"));
	QCOMPARE(Series::seasonOf("Babylon 5 Season 3"), 3);
	QCOMPARE(Series::seasonOf("24 Staffel 3"), 3);
	QCOMPARE(names("1970 Taxi nach Leipzig.mkv"), QString());
	QCOMPARE(names("2019-05-01 Late.mkv"), QString());
	QCOMPARE(Series::seasonOf("Extras"), -1);
	QCOMPARE(names("Pilot.mkv"), QString());
	QCOMPARE(names("Beetlejuice - 25 - Boris.avi"), QString());
}

void TestDuplicates::series()
{
	const auto show = [](const QString &name, int season, int first, int last, int height = 0) {
		Series::Show result;
		result.name	 = name;
		result.title = Series::titleOf(name);
		for(int i = first; i <= last; i++) result.episodes << (season + 1) * 1000 + i;
		result.files = result.numbered = last - first + 1;
		result.height = height;
		result.width  = height * 16 / 9;
		return result;
	};
	// the better picture, if nothing is missing
	auto found = Series::find({show("Airwolf", 1, 1, 10, 576), show("Alf", 1, 1, 10), show("Airwolf 1080p x265", 1, 1, 10, 1080)});
	QCOMPARE(found.size(), 1);
	QCOMPARE(found.constFirst().constFirst().show, 2);
	QVERIFY(found.constFirst().at(1).missing.isEmpty() && (found.constFirst().at(1).level == Likely));
	// a complete one is better than a better picture; each may lack something
	found = Series::find({show("Doom Patrol 1080p", 1, 1, 5, 1080), show("Doom Patrol 720p", 1, 2, 10, 720)});
	QCOMPARE(found.constFirst().constFirst().show, 1);
	QCOMPARE(found.constFirst().at(0).missing.size(), 1);
	QCOMPARE(found.constFirst().at(1).missing.size(), 5);
	// other seasons, and made once more
	QCOMPARE(Series::find({show("V", 1, 1, 5), show("V 720p", 2, 1, 5)}).constFirst().at(1).level, Possible);
	found = Series::find({show("Duck Tales", 1, 1, 5), show("Duck Tales (2017)", 1, 1, 9)});
	QCOMPARE(found.constFirst().at(1).level, Possible);
	QVERIFY(found.constFirst().at(0).missing.isEmpty() && found.constFirst().at(1).missing.isEmpty());
	QVERIFY(Series::find({show("The Twilight Zone (2002)", 1, 1, 5), show("The Twilight Zone (2019) 720p", 1, 1, 5)}).isEmpty());
	// counted in another way: nothing can be said about what is missing
	found = Series::find({show("Conan", 1, 1, 20), show("Conan 720p", -1, 1, 30)});
	QVERIFY(found.constFirst().at(0).missing.isEmpty() && found.constFirst().at(1).missing.isEmpty());
	QCOMPARE(found.constFirst().constFirst().show, 1);
	// a number that is the same everywhere is none: then the number of files counts
	Series::Show broke = show("Broke", 1, 1, 1), more = show("Broke 720p", 1, 1, 1);
	more.files = more.numbered = 4;
	QCOMPARE(Series::find({broke, more}).constFirst().constFirst().show, 1);
	// only the name of the folder, and dots in it are no suffix
	QCOMPARE(Series::titleOf("The.Show.720p.x265").key, QString("the show"));
	QCOMPARE(Series::titleOf("24").key, QString("24"));
}

void TestDuplicates::naming()
{
	const auto of = [](const QString &name, const QStringList &patterns, const QStringList &words = {}) {
		const FilmTitle title = FilmTitle::of(name, FilmNaming(patterns, words));
		return title.key + "/" + QString::number(title.year) + "/" + FilmTitle::names(title.marks).join(",");
	};
	const QStringList usual = {"{title} ({year}) {rest}"};
	QCOMPARE(of("The GERMAN DC (2019) UNCUT 1080p.mkv", usual), QString("the german dc/2019/Uncut"));
	QVERIFY(of("The GERMAN DC (2019) UNCUT 1080p.mkv", {}) != of("The GERMAN DC (2019) UNCUT 1080p.mkv", usual));		// what it is good for
	QCOMPARE(of("Alien (1979).mkv", usual), QString("alien/1979/"));		// nothing more to say
	QCOMPARE(of("Alien 3 UNCUT AC3.mkv", usual), of("Alien 3 UNCUT AC3.mkv", {}));		// does not fit
	QCOMPARE(of("1979 - Alien - DC.mkv", {"{Jahr} - {Titel} - {Rest}"}), QString("alien/1979/Director's Cut"));
	QCOMPARE(of("Alien [1979].mkv", {"{title} [{year}]"}), QString("alien/1979/"));
	QCOMPARE(of("Der.Film.2018.German.1080p.mkv", {"{title} {year} {rest}"}), QString("der film/2018/"));
	QCOMPARE(of("Ironheart UNCUT EM.mkv", {}, {"em"}), QString("ironheart/0/Uncut"));
	QCOMPARE(of("Emma.mkv", {}, {"em"}), QString("emma/0/"));
	QCOMPARE(of("Film Mein Archiv.mkv", {}, {"Mein Archiv"}), QString("film/0/"));
	// numbers of episodes are no title, whatever the pattern says
	QCOMPARE(of("S01E01 - Pilot.mkv", {"{title} - {rest}"}), of("S01E01 - Pilot.mkv", {}));
	QCOMPARE(of("12 - Wale.mkv", {"{title} - {rest}"}), of("12 - Wale.mkv", {}));
	QCOMPARE(of("S01E01 (2019) 1080p.mkv", usual), of("S01E01 (2019) 1080p.mkv", {}));
	QCOMPARE(of("300 (2006) 1080p.mkv", usual), QString("300/2006/"));
	QCOMPARE(of("Der Uncut Film (1999).mkv", usual), QString("der uncut film/1999/"));		// fits without a rest
	QCOMPARE(of("Alien.mkv", {"{title} - {rest}"}), QString("alien/0/"));
	const QString composed = QString::fromUtf8("F\u00fcr {title} - {rest}");
	FilmNaming::Parts found;
	QVERIFY(FilmNaming({composed.normalized(QString::NormalizationForm_D)}, {}).match(QString::fromUtf8("F\u00fcr Emma - x"), found));
	QCOMPARE(found.title, QString("Emma"));
	QCOMPARE(FilmNaming::wrong({"{title}", "", "{year} x"}), 2);
	QCOMPARE(FilmNaming::wrong({"{title} {title}"}), 0);
	QCOMPARE(FilmNaming::wrong({"{title} {foo}"}), 0);
	QCOMPARE(FilmNaming::wrong({"{title} (*[ {rest}"}), -1);		// signs are only signs
	QVERIFY(FilmNaming({}, {}).isEmpty() && FilmNaming({" "}, {""}).isEmpty() && (FilmNaming().number() == 0));
	QVERIFY(FilmNaming(usual, {}).number() != FilmNaming(usual, {"EM"}).number());
	FilmNaming::Parts parts;
	QVERIFY(!FilmNaming({"{title} {year} {rest}"}, {}).match(QString(200, 'a') + QString(" b").repeated(200), parts));
}

void TestDuplicates::albumNames()
{
	const auto name = [](const QString &folder, const QString &album = QString(), const QString &artist = QString()) {
		const Albums::Album result = Albums::named(folder, album, artist);
		return result.artist + "/" + result.key;
	};
	QCOMPARE(name("Queen - Innuendo (1991) [FLAC]"), QString("queen/innuendo"));
	QCOMPARE(name("Queen - 1991 - Innuendo"), QString("queen/innuendo"));
	QCOMPARE(name("1991 - Innuendo (320 kbps)"), QString("/innuendo"));
	QCOMPARE(name("Queen_-_Innuendo"), QString("queen/innuendo"));
	QCOMPARE(name("x", "Innuendo", "Queen"), QString("queen/innuendo"));
	QCOMPARE(name("x", "Stadium Arcadium (Disc 2)", "Red Hot Chili Peppers"), QString("red hot chili peppers/stadium arcadium"));
	QCOMPARE(name("Hits", "Bravo Hits 12", "Various Artists"), QString("/bravo hits 12"));
	QCOMPARE(name("1984", "1984", "Van Halen"), QString("van halen/1984"));
	QVERIFY(Albums::isDisc("CD1") && Albums::isDisc("Disc 2 - Live") && !Albums::isDisc("CDs") && !Albums::isDisc("Discovery"));
	QCOMPARE(Albums::track("01 - Queen - Innuendo.mp3", QString(), 0).key, QString("innuendo"));
	QCOMPARE(Albums::track("1-03_Headlong.mp3", QString(), 0).key, QString("headlong"));
	QCOMPARE(Albums::track("99 Luftballons.mp3", "99 Luftballons", 0).key, QString("99 luftballons"));
	for(const char *name : {"07.flac", "Track 01.mp3", "Track01.mp3", "AudioTrack 01.mp3", "01 - Track 01.mp3", "Titel 3.mp3"}) QCOMPARE(Albums::track(name, QString(), 0).key, QString());
	QCOMPARE(name("Queen - Innuendo", "Unknown Album"), QString("queen/innuendo"));
}

void TestDuplicates::albums()
{
	const auto album = [](const QString &folder, const QStringList &tracks, int bitRate, bool lossless = false) {
		Albums::Album result = Albums::named(folder, QString(), QString());
		qint64		  length = 200000;
		for(const QString &track : tracks) result.tracks << Albums::track(track + ".mp3", QString(), length += 7000);
		result.files	= static_cast<int>(tracks.size());
		result.bitRate	= bitRate;
		result.lossless = lossless;
		return result;
	};
	const QStringList innuendo = {"01 - Innuendo", "02 - Headlong", "03 - Delilah", "04 - Bijou"};
	auto found = Albums::find({album("Queen - Innuendo", innuendo, 320), album("Innuendo [FLAC]", innuendo, 900, true), album("Queen - Jazz", {"01 - Mustapha"}, 320)});
	QCOMPARE(found.size(), 1);
	QCOMPARE(found.constFirst().constFirst().album, 1);
	QCOMPARE(found.constFirst().at(1).level, Likely);		// the tracks say so, though one does not name the artist
	// a complete one is better
	found = Albums::find({album("Queen - Innuendo", innuendo, 192), album("Queen - Innuendo [FLAC]", innuendo.mid(0, 3), 900, true)});
	QCOMPARE(found.constFirst().constFirst().album, 0);
	QCOMPARE(found.constFirst().at(1).missing, QStringList({"04 - Bijou"}));
	// other titles, but of the same length
	QCOMPARE(Albums::find({album("Queen - Innuendo", innuendo, 192), album("Queen - Innuendo", {"Track01", "Track02", "Track03", "Track04"}, 192)}).constFirst().at(1).missing.size(), 0);
	// only called the same
	Albums::Album first = album("Greatest Hits", {"Bohemian Rhapsody", "Killer Queen"}, 192), second = album("Greatest Hits", {"Dancing Queen", "Waterloo", "Fernando"}, 192);
	for(Albums::Track &track : second.tracks) track.duration += 3500;
	QVERIFY(Albums::find({first, second}).isEmpty());
	QVERIFY(Albums::find({album("Queen - Greatest Hits", innuendo, 192), album("Abba - Greatest Hits", innuendo, 192)}).isEmpty());
	// "Track 01" is in all of them, and some lengths are the same by chance
	const auto random = [](unsigned seed, bool titles) {
		Albums::Album result = Albums::named("Greatest Hits", QString(), QString());
		for(int i = 1; i <= 18; i++) {
			seed = seed * 1103515245U + 12345U;
			result.tracks << Albums::track(QString("Track %1.mp3").arg(i), titles ? QString("Song %1").arg(seed) : QString(), 150000 + (seed >> 8) % 180000);
		}
		return result;
	};
	for(unsigned i = 1; i <= 200; i++) QVERIFY(Albums::find({random(i, i % 2), random(i + 1000, i % 3)}).isEmpty());
	QCOMPARE(Albums::find({random(5, false), random(5, true)}).constFirst().at(1).level, Likely);		// but one without titles is found

	// before the tracks are read the names have to do
	first.tracks.clear();
	QCOMPARE(Albums::find({first, second}).size(), 1);
	QVERIFY(Albums::find({}).isEmpty());
}

QTEST_GUILESS_MAIN(TestDuplicates)
#include "tst_duplicates.moc"
