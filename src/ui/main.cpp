// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "appsettings.h"
#include "background.h"
#include "documentreader.h"
#include "icons.h"
#include "mainwin.h"

#include <QApplication>
#include <QFileInfo>
#include <QImageReader>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

#include <memory>

extern const char BuildTime[];		// made by scripts/buildtime.cmake

int main(int argc, char *argv[])
{
	// started by itself to read a PDF, see DocumentReader
	if(DocumentReader::isHelper(argc, argv)) return DocumentReader::help();

	QApplication app(argc, argv);

	QApplication::setApplicationName("Thumbarium");
	QApplication::setApplicationVersion(THUMBARIUM_VERSION);
	app.setProperty("buildTime", QString::fromLatin1(BuildTime));		// for the About dialog

	// large scans are fine, but a damaged header must not claim all memory
	QImageReader::setAllocationLimit(4096);

	// German systems get German, all others English; the English file only has
	// the plural forms
	const bool	german = (QLocale::system().language() == QLocale::German);
	QTranslator qtTexts, texts;
	if(german && qtTexts.load("qtbase_de", QLibraryInfo::path(QLibraryInfo::TranslationsPath))) app.installTranslator(&qtTexts);
	if(texts.load(german ? ":/i18n/thumbarium_de.qm" : ":/i18n/thumbarium_en.qm")) app.installTranslator(&texts);

	QApplication::setWindowIcon(Icons::get("thumbarium"));

	MainWin win;
	win.show();

	// a catalog given on the command line, or the last one
	const QStringList arguments = QApplication::arguments();
	const QString	  last		= AppSettings().value("lastCatalog").toString();
	if(arguments.size() > 1) {
		win.useCatalog(arguments.at(1), false);
	} else if(!last.isEmpty()) {
		const auto there = std::make_shared<bool>(false);
		if(Background::run(&win, MainWin::tr("Opening the catalog ..."), [there, last] { *there = QFileInfo::exists(last); }) && *there) win.useCatalog(last, false);
	}

	return app.exec();
}
