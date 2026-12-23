// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "database.h"
#include "tags.h"

class QTreeWidget;

// What is in the catalog: files, sizes and playing time by medium, type, codec
// and resolution
class StatisticsWin : public QDialog
{
	Q_OBJECT

	public:
		struct Sum {
			qint64 files	= 0;
			qint64 size		= 0;
			qint64 duration = 0;		// ms

			void add(qint64 bytes, qint64 ms) { files++; size += bytes; duration += ms; }
		};
		struct Row {
			QString name;
			QColor	color;				// of the tag, may be invalid
			Sum		sum;
		};
		struct Data {
			bool	   ok = false;
			Sum		   all, photos, films, music, other;
			qint64	   media = 0, folders = 0, unreadable = 0, pending = 0;
			qint64	   previews = 0, previewBytes = 0;
			QList<Row> perMedium, perType, perCodec, perResolution;
		};

		explicit StatisticsWin(DataBase *db, QWidget *parent = nullptr);

		static Data collect(DataBase *db);

	private:
		static QTreeWidget *table(const QString &title, const QList<Row> &rows, const Sum &all);
};
