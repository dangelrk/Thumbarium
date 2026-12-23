// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "browserview.h"

#include <QDebug>

#include "appsettings.h"
#include <QPixmap>
#include <QIcon>
#include <QList>

#include "thumbnailrecord.h"

BrowserView::BrowserView(QWidget *widget, QLayout *layout) : QWidget(widget)
{
	ui.setupUi(this);
	layout->addWidget(this);

	mDB     = nullptr;
	mThumbs = nullptr;
	mCurrentEntry = 0;

	mContentView = new ContentView(this, ui.widgetContent);
	mFolderView	 = new FolderView(this, ui.widgetFolder, mContentView);

	AppSettings settings;
	QList<int> currentSizes;

	currentSizes = ui.splitterDCF->sizes();
	currentSizes[0] = settings.value("splitterdcf0", currentSizes[0]).toInt();
	currentSizes[1] = settings.value("splitterdcf1", currentSizes[1]).toInt();
	ui.splitterDCF->setSizes(currentSizes);

	currentSizes = ui.splitterCF->sizes();
	currentSizes[0] = settings.value("splittercf0", currentSizes[0]).toInt();
	currentSizes[1] = settings.value("splittercf1", currentSizes[1]).toInt();
	ui.splitterCF->setSizes(currentSizes);

	currentSizes = ui.splitterDTT->sizes();
	currentSizes[0] = settings.value("splitterdtt0", currentSizes[0]).toInt();
	currentSizes[1] = settings.value("splitterdtt1", currentSizes[1]).toInt();
	currentSizes[2] = settings.value("splitterdtt2", currentSizes[2]).toInt();
	ui.splitterDTT->setSizes(currentSizes);

	mPreviewQuality = settings.value("PreviewQuality", 0).toInt();

}

BrowserView::~BrowserView()
{
	AppSettings settings;
	QList<int> currentSizes;

	currentSizes = ui.splitterDCF->sizes();
	settings.setValue("splitterdcf0", currentSizes[0]);
	settings.setValue("splitterdcf1", currentSizes[1]);

	currentSizes = ui.splitterCF->sizes();
	settings.setValue("splittercf0", currentSizes[0]);
	settings.setValue("splittercf1", currentSizes[1]);

	currentSizes = ui.splitterDTT->sizes();
	settings.setValue("splitterdtt0", currentSizes[0]);
	settings.setValue("splitterdtt1", currentSizes[1]);
	settings.setValue("splitterdtt2", currentSizes[2]);

	if(mFolderView != nullptr) delete mFolderView;
	if(mContentView != nullptr) delete mContentView;
	if(mThumbs != nullptr) delete mThumbs;
}

bool BrowserView::setDataBase(DataBase *db)
{
	mDB = db;

	clearDetailView();
	mCurrentEntry = 0;

	if(mThumbs != nullptr) {
		delete mThumbs;
		mThumbs = nullptr;
	}
	if(mDB != nullptr) {
		mThumbs = new ThumbnailList(mDB);
		if(mThumbs == nullptr) {
			return false;
		}
		mFolderView->setDataBase(mDB);
	}

	return true;
}

void BrowserView::refresh()
{
	mFolderView->reloadIf(FolderRecord::TopLevel);
}

void BrowserView::clearDetailView()
{
	foreach(ThumbPreviewLabel *it, mThumbView) {
		ui.layoutThumbs->removeWidget(it);
		delete it;
	}

	mThumbView.clear();
}

void BrowserView::selectEntry(DataBase::Id entryid)
{
	if(entryid == mCurrentEntry) return;

	ThumbnailList::iterator  it;
	ThumbnailRecord			*tn;
	int height;

	clearDetailView();

	mThumbs->read(entryid);

	height = ui.scrollAreaT->viewport()->height();

	for(it = mThumbs->begin(); it != mThumbs->end(); ++it) {
		tn = *it;

		// http://stackoverflow.com/questions/21354516/is-possible-to-put-an-image-instead-of-a-button-and-make-it-clickable
		// http://stackoverflow.com/questions/8211982/qt-resizing-a-qlabel-containing-a-qpixmap-while-keeping-its-aspect-ratio
		ThumbPreviewLabel	*lab = new ThumbPreviewLabel(ui.widgetThumbs);
		QPixmap				 pm;

		pm.loadFromData(tn->getImageData());
		switch(mPreviewQuality) {
			case 1:
				lab->setPixmap(pm.scaledToHeight(height, Qt::SmoothTransformation));
				break;
			default:
				lab->setPixmap(pm.scaledToHeight(height, Qt::FastTransformation));
		}

		lab->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
		lab->setMinimumHeight(height);
		ui.layoutThumbs->addWidget(lab);
		mThumbView.append(lab);
	}

	mCurrentEntry = entryid;

}
