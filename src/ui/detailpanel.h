// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "maplink.h"

#include <QClipboard>
#include <QWidget>

#include "entrydetail.h"
#include "entrymeta.h"
#include "entrymodel.h"
#include "previewview.h"

class QLabel;
class QPushButton;
class QTimer;

// Preview and data of the selected file
class DetailPanel : public QWidget
{
	Q_OBJECT

	public:
		explicit DetailPanel(QWidget *parent = nullptr);

		// The name at once, the rest as soon as it is read. "tree" tells the place.
		void showEntry(CatalogReader *reader, const EntryModel::Item &item, const FolderTree &tree);
		DataBase::Id entry() const { return mEntry; }		// 0: none, or a folder
		void clear();
		void updateIcons();		// after the theme has changed

		// What is known about a file, names with a colon. Also for the export.
		struct Row {
			QString label;
			QString text;
			QString link = QString();		// a map
		};
		typedef QList<Row> Rows;
		static Rows rows(const EntryModel::Item &item, const EntryDetail *detail, const EntryMeta::Values &own, qint64 modified, const QString &error, MapLink::Service map);

		PreviewView *preview() const { return mView; }

	signals:
		void previewRequested();
		void openRequested();
		void editRequested();
		void failed();		// the catalog cannot be read

	private:
		struct Data {
			bool				  known = false;
			EntryDetail			  detail;
			EntryMeta::Values	  own;		// what people entered
			PreviewView::Pictures pictures;
			qint64				  modified = 0;
			QString				  error;
		};

		PreviewView *mView;
		QLabel		*mName;
		QLabel		*mData;
		QString		 mRows;
		QString		 mPlace;		// the first ones
		QPushButton *mOpen;
		QPushButton *mEdit;
		QTimer		*mClear;		// what was there before stays for a moment
		DataBase::Id mEntry = 0;
		int			 mFailures = 0;		// of this file

		void showData(const EntryModel::Item &item, const Data &data);
		void cleanClipboard(QClipboard::Mode mode);
		void addRow(const QString &label, const QString &text, const QString &link = QString());
};
