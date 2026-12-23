// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "folderviewitem.h"

FolderViewItem::FolderViewItem(QWidget *widget, FolderRecord *folder, QObject *folderview, int width, int height) : QWidget(widget), mFolder(folder)
{
	ui.setupUi(this);

	switch(mFolder->getType()) {
		case FolderRecord::FR_DVD:
			mIcon.addFile(QStringLiteral(":/icons/disc-3.svg"), QSize(), QIcon::Normal, QIcon::Off);
			break;
		case FolderRecord::FR_BD:
			mIcon.addFile(QStringLiteral(":/icons/disc-2.svg"), QSize(), QIcon::Normal, QIcon::Off);
			break;
		case FolderRecord::FR_CD:
			mIcon.addFile(QStringLiteral(":/icons/disc.svg"), QSize(), QIcon::Normal, QIcon::Off);
			break;
		case FolderRecord::FR_HDD:
			mIcon.addFile(QStringLiteral(":/icons/hard-drive.svg"), QSize(), QIcon::Normal, QIcon::Off);
			break;
		case FolderRecord::FR_FOLDER:
		case FolderRecord::FR_UNKNOWN:
			mIcon.addFile(QStringLiteral(":/icons/folder.svg"), QSize(), QIcon::Normal, QIcon::Off);
			break;
		case FolderRecord::FR_OTHER:
			mIcon.addFile(QStringLiteral(":/icons/package.svg"), QSize(), QIcon::Normal, QIcon::Off);
			break;
		case FolderRecord::FR_NETWORK:
			mIcon.addFile(QStringLiteral(":/icons/network.svg"), QSize(), QIcon::Normal, QIcon::Off);
			break;
		case FolderRecord::FR_FLASH:
			mIcon.addFile(QStringLiteral(":/icons/usb.svg"), QSize(), QIcon::Normal, QIcon::Off);
			break;
		case FolderRecord::FR_PARENT:
			mIcon.addFile(QStringLiteral(":/icons/folder-up.svg"), QSize(), QIcon::Normal, QIcon::Off);
			break;
		case FolderRecord::FR_ROOT:
			mIcon.addFile(QStringLiteral(":/icons/house.svg"), QSize(), QIcon::Normal, QIcon::Off);
			break;
		default:
			mIcon.addFile(QStringLiteral(":/icons/folder-up.svg"), QSize(), QIcon::Normal, QIcon::Off);
	}
	ui.labCaption->setText(mFolder->getName());
	ui.btnFolder->setIcon(mIcon);
	ui.btnFolder->setIconSize(QSize(width, height));

	connect(ui.btnFolder, SIGNAL(clicked()), this, SLOT(folder_clicked()));
	connect(this, SIGNAL(selectFolder(DataBase::Id)), folderview, SLOT(selectFolder(DataBase::Id)));
}

FolderViewItem::~FolderViewItem()
{

}

void FolderViewItem::folder_clicked()
{
	emit selectFolder(mFolder->getId());
}
