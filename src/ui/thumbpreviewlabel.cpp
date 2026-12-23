// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "thumbpreviewlabel.h"

ThumbPreviewLabel::ThumbPreviewLabel(QWidget* parent)
	: QLabel(parent)
{
	this->setMinimumSize(1,1);
}

ThumbPreviewLabel::~ThumbPreviewLabel()
{
}

void ThumbPreviewLabel::mousePressEvent(QMouseEvent* event)
{
	Q_UNUSED(event)

	emit clicked();
}

void ThumbPreviewLabel::setPixmap(const QPixmap &p)
{
	pix = p;
	QLabel::setPixmap(p);
}

int ThumbPreviewLabel::heightForWidth(int width) const
{
	return ((qreal)pix.height()*width)/pix.width();
}

QSize ThumbPreviewLabel::sizeHint() const
{
	int w = this->width();
	return QSize(w, heightForWidth(w));
}

void ThumbPreviewLabel::resizeEvent(QResizeEvent *e)
{
	Q_UNUSED(e)

	if(!pix.isNull()) {
		QLabel::setPixmap(pix.scaled(this->size(), Qt::KeepAspectRatio)); //, Qt::SmoothTransformation
	}
}
