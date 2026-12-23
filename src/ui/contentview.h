// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QObject>
#include <QList>

#include "flowlayout.h"
#include "contentviewitem.h"
#include "entrylist.h"
#include "entryrecord.h"

class ContentView : QObject
{
	Q_OBJECT

	public:
		explicit ContentView(QObject *parent, QWidget *widget);
		virtual ~ContentView();

		bool setDataBase(DataBase *db);
		void updateView(DataBase::Id folderid);

	private:
		QObject		*mParent;
		QWidget		*mWidget;
		DataBase	*mDB;
		FlowLayout	*mLayout;
		EntryList	*mEntries;
		int			 mThumbWidth;
		int			 mThumbHeight;
		bool		 mThumbAspect;
		int			 mPreviewQuality;

		QList<ContentViewItem *>	mItems;

		void clearLayout();
};
