// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "database.h"
#include "settingsrecord.h"

#include <QTemporaryDir>
#include <QtTest>

class TestCatalog : public QObject
{
	Q_OBJECT

	private slots:
		void createAndReopen();
};

void TestCatalog::createAndReopen()
{
	QTemporaryDir dir;
	DataBase db;

	QVERIFY(db.init());
	db.setFile(dir.filePath("a.thumbarium"));
	QVERIFY(db.create());
	db.close();
	QVERIFY(db.open());
	QCOMPARE(db.getSettings()->getThumbnailsPerVideo(), 15);
	db.close();
}

QTEST_MAIN(TestCatalog)
#include "tst_catalog.moc"
