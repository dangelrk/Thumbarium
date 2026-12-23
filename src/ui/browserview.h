// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QWidget>
#include <QList>

#include "folderview.h"
#include "contentview.h"
#include "database.h"
#include "thumbnaillist.h"
#include "thumbpreviewlabel.h"

#include "ui_browserwidget.h"

class BrowserView : public QWidget
{
	Q_OBJECT

	public:
		explicit BrowserView(QWidget *widget, QLayout *layout);
		virtual ~BrowserView();

		bool	 setDataBase(DataBase *db);
		void	 refresh();

	private:
		Ui::browserWidget			  ui;
		DataBase					 *mDB;
		FolderView					 *mFolderView;
		ContentView					 *mContentView;
		DataBase::Id				  mCurrentEntry;
		ThumbnailList				 *mThumbs;
		QList<ThumbPreviewLabel *>	  mThumbView;
		int							  mPreviewQuality;

		void	clearDetailView();

	private slots:
		void selectEntry(DataBase::Id entryid);
};
