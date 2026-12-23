// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "contentviewitem.h"

#include "thumbnailrecord.h"

ContentViewItem::ContentViewItem(QWidget *widget, EntryRecord *entry, int tw, int th, int quality, DataBase *db, QObject *browserview) : QWidget(widget), mEntry(entry)
{
	ui.setupUi(this);

	QPixmap pm;

	switch(mEntry->getGenericType()) {
		case FileType::GT_AUDIO:
			mIcon.addFile(QStringLiteral(":/icons/music.svg"), QSize(), QIcon::Normal, QIcon::Off);
			break;
		case FileType::GT_IMAGE:
		case FileType::GT_RAWIMAGE:
		case FileType::GT_VIDEO:
			{
				ThumbnailRecord thumb(db);

				if(thumb.loadByEntry(mEntry->getId())) {
					QPixmap pm;

					pm.loadFromData(thumb.getImageData());
					if((pm.width() != tw) && (pm.height() != th)) {
						switch(quality) {
							case 1:
								mIcon.addPixmap(pm.scaled(tw, th, Qt::KeepAspectRatio, Qt::SmoothTransformation));
								break;
							default:
								mIcon.addPixmap(pm.scaled(tw, th, Qt::KeepAspectRatio, Qt::FastTransformation));
						}
					}
				} else {
					if(mEntry->getGenericType() == FileType::GT_VIDEO) {
						mIcon.addFile(QStringLiteral(":/icons/film.svg"), QSize(), QIcon::Normal, QIcon::Off);
					} else {
						mIcon.addFile(QStringLiteral(":/icons/image.svg"), QSize(), QIcon::Normal, QIcon::Off);
					}
				}
			}
			break;
		case FileType::GT_UNKNOWN:
		default:
			mIcon.addFile(QStringLiteral(":/icons/file.svg"), QSize(), QIcon::Normal, QIcon::Off);
			break;
	}

	ui.labCaption->setText(mEntry->getFileName() + "\n" + formatSize(mEntry->getFileSize()));
	ui.btnImage->setIcon(mIcon);
	ui.btnImage->setIconSize(QSize(tw, th));

	connect(ui.btnImage, SIGNAL(clicked()), this, SLOT(entry_clicked()));
	connect(this, SIGNAL(selectEntry(DataBase::Id)), browserview, SLOT(selectEntry(DataBase::Id)));
}

ContentViewItem::~ContentViewItem()
{


}

void ContentViewItem::entry_clicked()
{
	emit selectEntry(mEntry->getId());
}

QString ContentViewItem::formatSize(qint64 filesize)
{
	QString res;

	if(filesize < 1024) {
		// Byte
		res = tr("%1 Byte").arg(filesize);
	} else if(filesize < (1024 * 1024)) {
		// Kibibyte
		res = tr("%1 KiB").arg((double)(filesize / 1024.0), 0, 'f', 2);
	} else if(filesize < (1024 * 1024 * 1024)) {
		// Mibibyte
		res = tr("%1 MiB").arg((double)(filesize / (1024.0 * 1024.0)), 0, 'f', 2);
	} else {
		// Gibibyte
		res = tr("%1 GiB").arg((double)(filesize / (1024.0 * 1024.0 * 1024.0)), 0, 'f', 2);
	}

	return res;
}
