// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QImage>
#include <QPixmap>
#include <QWidget>

#include <functional>

#include "database.h"
#include "mediareader.h"

class QAction;
class QCheckBox;
class QLabel;
class QListWidget;
class QTimer;

// A picture that fits its widget, or zoomed with the mouse wheel
class PictureLabel : public QWidget
{
	Q_OBJECT

	public:
		explicit PictureLabel(QWidget *parent = nullptr);

		void setPicture(const QPixmap &picture, const QString &text = QString());
		void setEnlarge(bool enlarge);		// small pictures as well fill the widget
		void setZoomable(bool zoomable) { mZoomable = zoomable; }

		const QPixmap &picture() const { return mPicture; }
		QRectF		   target() const;		// where the picture is drawn
		bool		   isFitted() const { return mZoom == 0.0; }
		double		   zoom() const;		// 1.0: one pixel of the picture is one on the screen
		double		   fittedZoom() const;
		void		   setZoom(double zoom, const QPointF &anchor);
		void		   setZoom(double zoom) { setZoom(zoom, QRectF(rect()).center()); }

		QSize sizeHint() const override { return QSize(320, 240); }

	public slots:
		void fit();

	signals:
		void doubleClicked();
		void zoomChanged();

	protected:
		void paintEvent(QPaintEvent *event) override;
		void resizeEvent(QResizeEvent *event) override;
		void wheelEvent(QWheelEvent *event) override;
		void mousePressEvent(QMouseEvent *event) override;
		void mouseMoveEvent(QMouseEvent *event) override;
		void mouseReleaseEvent(QMouseEvent *event) override;
		void mouseDoubleClickEvent(QMouseEvent *) override { emit doubleClicked(); }

	private:
		QPixmap mPicture;
		QImage	mImage;						// the same, to scale it
		QPixmap mSharp;						// what is visible of it, scaled
		QRectF	mSharpFor;					// target() it was made for
		QSize	mSharpSize;					// and size of the widget
		QPointF mSharpAt;
		QTimer *mSharpen;
		QString mText;
		bool	mEnlarge  = true;
		bool	mZoomable = false;
		double	mZoom	  = 0.0;			// 0: fitted
		QPointF mCenter;					// point of the picture (0 to 1) in the middle of the widget
		QPointF mDrag;

		void moveCenter(const QPointF &center);
		void updateCursor();
		void sharpen();
};

// Shows the stored previews of a file: the photo, or the pictures of a film
// with a strip to choose from. Never touches the original.
class PreviewView : public QWidget
{
	Q_OBJECT

	public:
		// wants the picture of a film at this time as its thumbnail
		typedef std::function<void(DataBase::Id entry, qint64 ms)> ChooseFunction;

		// does not want these pictures of a film any more, "before" are all it has
		typedef std::function<void(DataBase::Id entry, const QList<qint64> &before, const QList<qint64> &keep)> RemoveFunction;

		// everything that is stored for a file, can be loaded in any thread
		struct Pictures {
			QImage		  photo;		// or thumbnail
			QList<QImage> frames;
			QList<qint64> times;
			qint64		  chosen = 0;

			bool load(DataBase *db, DataBase::Id source);
		};

		explicit PreviewView(QWidget *parent = nullptr);

		void showPictures(DataBase::Id entry, const Pictures &pictures);
		void clear();
		void setChooser(const ChooseFunction &choose) { mChoose = choose; }
		void setRemover(const RemoveFunction &remove);
		void addStripAction(QAction *action);
		void setEnlarge(bool enlarge);
		void setCompact(bool compact) { mCompact = compact; }	// the strip directly below the picture
		void showZoomBar();			// with the choice whether small pictures are enlarged, it is remembered
		void stepFrame(int step);		// to another picture of a film

		PictureLabel *picture() const { return mPicture; }
		QAction		 *chooseAction() const { return mUse; }
		QAction		 *removeAction() const { return mRemove; }

	signals:
		void doubleClicked();

	protected:
		void resizeEvent(QResizeEvent *event) override;

	private slots:
		void showFrame(int row);
		void useFrame();
		void removeFrames();

	private:
		PictureLabel   *mPicture;
		QListWidget	   *mStrip;
		QWidget		   *mBar;
		QWidget		   *mUseButton;
		QWidget		   *mZoomBar;
		QLabel		   *mPercent;
		QCheckBox	   *mFill;
		QAction		   *mUse;
		QAction		   *mRemove;
		QList<QPixmap>	mFrames;
		QList<qint64>	mTimes;
		int				mTitle = -1;		// row of the chosen thumbnail, -1: automatic
		DataBase::Id	mEntry = 0;
		bool			mCompact = false;
		bool			mEnlarge = true;
		ChooseFunction	mChoose;
		RemoveFunction	mRemover;

		void updateTitle();
		void updateHeight();
};
