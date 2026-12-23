// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "mainwin.h"

#include <QApplication>
#include <QImageReader>

int main(int argc, char *argv[])
{
	QApplication app(argc, argv);

	QApplication::setApplicationName("Thumbarium");
	QApplication::setApplicationVersion(THUMBARIUM_VERSION);

	QImageReader::setAllocationLimit(0);

	MainWin win;
	win.show();

	return app.exec();
}
