// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QObject>
#include <QList>

#include "flowlayout.h"
#include "folderviewitem.h"
#include "folderlist.h"
#include "folderrecord.h"
#include "contentview.h"

class FolderView : QObject
{
	Q_OBJECT

	public:
		explicit FolderView(QObject *parent, QWidget *widget, ContentView *contentview);
		virtual ~FolderView();

		bool setDataBase(DataBase *db);
		void reloadIf(DataBase::Id folderid);

	private:
		QObject			*mParent;
		QWidget			*mWidget;
		DataBase		*mDB;
		FlowLayout		*mLayout;
		FolderList		*mFolder;
		ContentView		*mContentview;
		DataBase::Id	 mCurrentId;

		QList<FolderViewItem *>	mItems;

		void clearLayout();

	private slots:
		void selectFolder(DataBase::Id folderid);
};
