// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "contentview.h"

#include <QDebug>
#include "appsettings.h"

ContentView::ContentView(QObject *parent, QWidget *widget) : QObject(parent), mWidget(widget)
{
	mParent	 = parent;
	mDB		 = nullptr;
	mEntries = nullptr;
	mLayout  = new FlowLayout;
	mWidget->setLayout(mLayout);

	AppSettings settings;

	mThumbWidth     = settings.value("ThumbnailIconW", 64).toInt();
	mThumbHeight    = settings.value("ThumbnailIconH", 64).toInt();
	mThumbAspect    = settings.value("ThumbnailIconAspect", false).toBool();
	mPreviewQuality = settings.value("PreviewQuality", 0).toInt();

}

ContentView::~ContentView()
{
	if(mEntries != nullptr) delete mEntries;
}

void ContentView::clearLayout()
{
	foreach(ContentViewItem *it, mItems) {
		mLayout->removeWidget(it);
		delete it;
	}

	mItems.clear();
}

bool ContentView::setDataBase(DataBase *db)
{
	clearLayout();
	mDB = db;

	if(mEntries != nullptr) {
		delete mEntries;
		mEntries = nullptr;
	}
	if(mDB != nullptr) {
		mEntries = new EntryList(mDB);
		if(mEntries == nullptr) {
			return false;
		}
	}

	return true;
}

void ContentView::updateView(DataBase::Id folderid)
{
	EntryList::iterator it;

	clearLayout();

	mEntries->read(folderid);

	for(it = mEntries->begin(); it != mEntries->end(); ++it) {
		ContentViewItem *item = new ContentViewItem(mWidget, *it, mThumbWidth, mThumbHeight, mPreviewQuality, mDB, mParent);
		if(item != nullptr) {
			mLayout->addWidget(item);
			mItems.append(item);
		}
	}
}
