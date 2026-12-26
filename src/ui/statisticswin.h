// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "catalogreader.h"
#include "folderrecord.h"
#include "tags.h"

class QLabel;
class QProgressBar;
class QTabWidget;
class QTreeWidget;

// What is in the catalog or on one medium: files, sizes and playing time by medium, type, codec
// and resolution. Opens at once and counts in the background.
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
			Sum		   all, photos, films, music, documents, comics, archives, fonts, other;
			qint64	   media = 0, folders = 0, unreadable = 0, pending = 0;
			qint64	   previews = 0, previewBytes = 0, fileSize = 0;
			double	   progress = 0.0;	// 0..1
			QList<Row> perMedium, perType, perCodec, perResolution;
		};

		// TopLevel: the whole catalog
		explicit StatisticsWin(const QString &catalog, DataBase::Id medium = FolderRecord::TopLevel, const QString &name = QString(), QWidget *parent = nullptr);

		// "step" gets what is counted so far, false stops
		typedef std::function<bool(const Data &)> Step;
		static Data collect(DataBase *db, DataBase::Id medium = FolderRecord::TopLevel, const Step &step = nullptr);

	private:
		CatalogReader mReader;
		DataBase::Id  mMedium;
		QTabWidget	 *mTabs;
		QProgressBar *mProgress;
		QLabel		 *mProblem;
		QList<QLabel *> mValues;		// of the overview
		QTreeWidget	 *mMedia = nullptr, *mTypes, *mCodecs, *mResolutions;

		void showData(const Data &data);

		static QTreeWidget *table(const QString &title);
		static void			fill(QTreeWidget *tree, const QList<Row> &rows, const Sum &all);
};
