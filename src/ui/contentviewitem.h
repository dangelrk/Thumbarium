// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QWidget>
#include <QIcon>

#include "entryrecord.h"
#include "database.h"

#include "ui_contentwidget.h"

class ContentViewItem : public QWidget
{
	Q_OBJECT

	public:
		enum Type {
			FT_Generic
		};

		explicit ContentViewItem(QWidget *widget, EntryRecord *entry, int tw, int th, int quality, DataBase *db, QObject *contentview);
		virtual ~ContentViewItem();

	private:
		EntryRecord		  *mEntry;
		DataBase::Id	   mId;
		QIcon			   mIcon;
		Ui::contentWidget  ui;

		QString formatSize(qint64 filesize);

	private slots:
		void entry_clicked();

	signals:
		void selectEntry(DataBase::Id entryid);

};
