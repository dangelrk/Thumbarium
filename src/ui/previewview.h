// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QPixmap>
#include <QWidget>

#include "database.h"

class QListWidget;

// A picture that always fits its widget
class PictureLabel : public QWidget
{
	Q_OBJECT

	public:
		explicit PictureLabel(QWidget *parent = nullptr);

		void setPicture(const QPixmap &picture, const QString &text = QString());

		QSize sizeHint() const override { return QSize(320, 240); }

	signals:
		void doubleClicked();

	protected:
		void paintEvent(QPaintEvent *event) override;
		void mouseDoubleClickEvent(QMouseEvent *) override { emit doubleClicked(); }

	private:
		QPixmap mPicture;
		QString mText;
};

// Shows the stored previews of a file: the photo, or the pictures of a film
// with a strip to choose from. Never touches the original.
class PreviewView : public QWidget
{
	Q_OBJECT

	public:
		explicit PreviewView(QWidget *parent = nullptr);

		void showEntry(DataBase *db, DataBase::Id entry);
		void clear();

	signals:
		void doubleClicked();

	private slots:
		void showFrame(int row);

	private:
		PictureLabel   *mPicture;
		QListWidget	   *mStrip;
		QList<QPixmap>	mFrames;
};
