// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "folderview.h"

#include <QDebug>
#include "appsettings.h"

FolderView::FolderView(QObject *parent, QWidget *widget, ContentView *contentview) : QObject(parent), mWidget(widget), mContentview(contentview)
{
	mParent = parent;
	mDB		= nullptr;
	mFolder = nullptr;
	mCurrentId = FolderRecord::TopLevel;
	mLayout = new FlowLayout;
	mWidget->setLayout(mLayout);
}

FolderView::~FolderView()
{
//	clearLayout();

	if(mFolder != nullptr) delete mFolder;
}

void FolderView::clearLayout()
{
	foreach(FolderViewItem *it, mItems) {
		mLayout->removeWidget(it);
		delete it;
	}

//	qDeleteAll(mItems.begin(), mItems.end());
	mItems.clear();
}

bool FolderView::setDataBase(DataBase *db)
{
	clearLayout();
	mDB = db;

	if(mFolder != nullptr) {
		delete mFolder;
		mFolder = nullptr;
	}
	if(mDB != nullptr) {
		mFolder = new FolderList(mDB);
		if(mFolder == nullptr) {
			return false;
		}
		mContentview->setDataBase(mDB);
		selectFolder(FolderRecord::TopLevel);
	}

	return true;
}

void FolderView::selectFolder(DataBase::Id folderid)
{
	FolderList::iterator it;

	AppSettings settings;

	int width  = settings.value("FolderIconW", 32).toInt();
	int height = settings.value("FolderIconH", 32).toInt();

	clearLayout();

	mFolder->read(folderid);

	for(it = mFolder->begin(); it != mFolder->end(); ++it) {
		if((*it)->getType() == FolderRecord::FR_PARENT) (*it)->setName(tr("Parent"));
		if((*it)->getType() == FolderRecord::FR_ROOT) (*it)->setName(tr("Root"));

		FolderViewItem *item = new FolderViewItem(mWidget, *it, this, width, height);
		if(item != nullptr) {
			mLayout->addWidget(item);
			mItems.append(item);
		}
	}

	mContentview->updateView(folderid);
	mCurrentId = folderid;
}

void FolderView::reloadIf(DataBase::Id folderid)
{
	if(folderid == mCurrentId) selectFolder(folderid);
}
