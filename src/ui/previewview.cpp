// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "previewview.h"

#include "entrydelegate.h"
#include "thumbnailrecord.h"

#include <QListWidget>
#include <QPainter>
#include <QScrollBar>
#include <QVBoxLayout>

PictureLabel::PictureLabel(QWidget *parent) : QWidget(parent)
{
	setMinimumSize(120, 90);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void PictureLabel::setPicture(const QPixmap &picture, const QString &text)
{
	mPicture = picture;
	mText	 = text;
	update();
}

void PictureLabel::paintEvent(QPaintEvent *)
{
	QPainter painter(this);

	if(mPicture.isNull()) {
		painter.setPen(palette().color(QPalette::PlaceholderText));
		painter.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, mText);
		return;
	}

	QSize		size  = mPicture.size();
	const QSize space = this->size() * devicePixelRatioF();
	if((size.width() > space.width()) || (size.height() > space.height())) size.scale(space, Qt::KeepAspectRatio);

	QRectF target(QPointF(0, 0), QSizeF(size) / devicePixelRatioF());
	target.moveCenter(QRectF(rect()).center());
	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	painter.drawPixmap(target, mPicture, QRectF(mPicture.rect()));
}

PreviewView::PreviewView(QWidget *parent) : QWidget(parent)
{
	mPicture = new PictureLabel;
	mStrip	 = new QListWidget;
	mStrip->setFlow(QListView::LeftToRight);
	mStrip->setWrapping(false);
	mStrip->setIconSize(QSize(112, 72));
	mStrip->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
	mStrip->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	mStrip->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
	mStrip->setViewMode(QListView::IconMode);
	mStrip->setMovement(QListView::Static);
	mStrip->setFixedHeight(72 + 2 * mStrip->fontMetrics().height() + mStrip->horizontalScrollBar()->sizeHint().height());
	mStrip->hide();

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->addWidget(mPicture, 1);
	layout->addWidget(mStrip);

	connect(mStrip, &QListWidget::currentRowChanged, this, &PreviewView::showFrame);
	connect(mPicture, &PictureLabel::doubleClicked, this, &PreviewView::doubleClicked);
}

void PreviewView::clear()
{
	mFrames.clear();
	mStrip->clear();
	mStrip->hide();
	mPicture->setPicture(QPixmap());
}

void PreviewView::showEntry(DataBase *db, DataBase::Id entry)
{
	clear();

	QSqlQuery query = db->newQuery();
	QPixmap	  photo;

	ThumbnailRecord::prepareFullSelectQueryByEntry(query, entry);
	query.exec();
	while(query.next()) {
		ThumbnailRecord record(db);
		record.setFromQuery(query);
		const MediaPreview &preview = record.getPreview();

		QPixmap pixmap;
		pixmap.loadFromData(preview.jpeg);
		if(preview.kind == MediaPreview::Frame) {
			mFrames.append(pixmap);
			mStrip->addItem(new QListWidgetItem(QIcon(pixmap), EntryDelegate::formatDuration(preview.timeMs)));
		} else {
			photo = pixmap;		// the large one comes last
		}
	}

	if(mFrames.isEmpty()) {
		mPicture->setPicture(photo, tr("No preview"));
	} else {
		mStrip->show();
		mStrip->setCurrentRow(0);
	}
}

void PreviewView::showFrame(int row)
{
	if((row >= 0) && (row < mFrames.size())) mPicture->setPicture(mFrames.at(row));
}
