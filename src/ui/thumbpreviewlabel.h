// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QObject>
#include <QLabel>
#include <QMouseEvent>
#include <QPixmap>
#include <QResizeEvent>

class ThumbPreviewLabel : public QLabel
{
	Q_OBJECT

	public:
		explicit ThumbPreviewLabel(QWidget* parent=0);
		~ThumbPreviewLabel();

		virtual int		heightForWidth(int width) const;
		virtual QSize	sizeHint() const;

	public slots:
		void setPixmap (const QPixmap &p);
		void resizeEvent(QResizeEvent *e);

	signals:
		void clicked();

	private:
		QPixmap pix;

	protected:
		void mousePressEvent(QMouseEvent *event);
};
