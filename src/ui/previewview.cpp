// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "previewview.h"

#include "entrydelegate.h"
#include "icons.h"
#include "thumbnailrecord.h"

#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

static const double SmallestZoom = 0.05;
static const double LargestZoom	 = 16.0;

PictureLabel::PictureLabel(QWidget *parent) : QWidget(parent), mCenter(0.5, 0.5)
{
	setMinimumSize(120, 90);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void PictureLabel::setPicture(const QPixmap &picture, const QString &text)
{
	mPicture = picture;
	mText	 = text;
	updateCursor();
	update();
	emit zoomChanged();
}

void PictureLabel::setEnlarge(bool enlarge)
{
	mEnlarge = enlarge;
	update();
}

double PictureLabel::zoom() const
{
	if(mPicture.isNull()) return 1.0;
	if(mZoom > 0.0) return mZoom;

	const QSizeF space = QSizeF(size()) * devicePixelRatioF();
	const double fitted = qMin(space.width() / mPicture.width(), space.height() / mPicture.height());

	return mEnlarge ? fitted : qMin(fitted, 1.0);
}

QRectF PictureLabel::target() const
{
	const QSizeF  size	 = QSizeF(mPicture.size()) * zoom() / devicePixelRatioF();
	const QPointF middle = QRectF(rect()).center();

	// centred while it fits, otherwise the chosen point is in the middle
	const auto place = [](double space, double length, double middle, double center) { return (length <= space) ? (space - length) / 2.0 : qBound(space - length, middle - center * length, 0.0); };

	return QRectF(QPointF(place(width(), size.width(), middle.x(), mCenter.x()), place(height(), size.height(), middle.y(), mCenter.y())), size);
}

void PictureLabel::moveCenter(const QPointF &center)
{
	mCenter = center;

	// not beyond the edge, or dragging back would seem to do nothing at first
	const QRectF shown = target();
	if(!shown.isEmpty()) mCenter = QPointF((width() / 2.0 - shown.x()) / shown.width(), (height() / 2.0 - shown.y()) / shown.height());
	update();
}

// The point of the picture below "anchor" stays where it is
void PictureLabel::setZoom(double zoom, const QPointF &anchor)
{
	if(mPicture.isNull()) return;

	const QRectF  before = target();
	const QPointF point((anchor.x() - before.x()) / before.width(), (anchor.y() - before.y()) / before.height());

	mZoom = qBound(SmallestZoom, zoom, LargestZoom);
	const QSizeF size = QSizeF(mPicture.size()) * mZoom / devicePixelRatioF();
	moveCenter(QPointF(point.x() + (width() / 2.0 - anchor.x()) / size.width(), point.y() + (height() / 2.0 - anchor.y()) / size.height()));
	updateCursor();
	emit zoomChanged();
}

void PictureLabel::fit()
{
	mZoom	= 0.0;
	mCenter = QPointF(0.5, 0.5);
	updateCursor();
	update();
	emit zoomChanged();
}

void PictureLabel::updateCursor()
{
	const QRectF shown = target();
	const bool	 larger = mZoomable && !mPicture.isNull() && !isFitted() && ((shown.width() > width()) || (shown.height() > height()));

	if(larger) setCursor(Qt::OpenHandCursor);
	else	   unsetCursor();
}

void PictureLabel::paintEvent(QPaintEvent *)
{
	QPainter painter(this);

	if(mPicture.isNull()) {
		painter.setPen(palette().color(QPalette::PlaceholderText));
		painter.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, mText);
		return;
	}

	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	painter.drawPixmap(target(), mPicture, QRectF(mPicture.rect()));
}

void PictureLabel::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	updateCursor();
	emit zoomChanged();
}

void PictureLabel::wheelEvent(QWheelEvent *event)
{
	if(!mZoomable || mPicture.isNull()) {
		event->ignore();
		return;
	}
	setZoom(zoom() * std::pow(1.2, event->angleDelta().y() / 120.0), event->position());
	event->accept();
}

void PictureLabel::mousePressEvent(QMouseEvent *event)
{
	mDrag = event->position();
	if(cursor().shape() == Qt::OpenHandCursor) setCursor(Qt::ClosedHandCursor);
}

void PictureLabel::mouseMoveEvent(QMouseEvent *event)
{
	if(!mZoomable || isFitted() || mPicture.isNull() || !(event->buttons() & Qt::LeftButton)) return;

	const QSizeF  size = target().size();
	const QPointF step = event->position() - mDrag;
	mDrag = event->position();
	moveCenter(mCenter - QPointF(step.x() / size.width(), step.y() / size.height()));
}

void PictureLabel::mouseReleaseEvent(QMouseEvent *)
{
	updateCursor();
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

	mUse = new QAction(tr("Use as thumbnail"), this);
	mUse->setToolTip(tr("Shows this picture in the list from now on, also after refreshing"));
	mStrip->setContextMenuPolicy(Qt::ActionsContextMenu);
	mStrip->addAction(mUse);
	QToolButton *use = new QToolButton;
	use->setDefaultAction(mUse);
	use->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	use->setFocusPolicy(Qt::NoFocus);
	mUseButton = use;

	mZoomBar = new QWidget;
	QHBoxLayout *zoom = new QHBoxLayout(mZoomBar);
	zoom->setContentsMargins(0, 0, 0, 0);
	const auto button = [&](const QString &text, const QString &tip, const QKeySequence &key, const std::function<void()> &slot) {
		QToolButton *result = new QToolButton;
		result->setText(text);
		result->setToolTip(tip + " (" + key.toString(QKeySequence::NativeText) + ")");
		result->setShortcut(key);
		result->setFocusPolicy(Qt::NoFocus);
		connect(result, &QToolButton::clicked, this, slot);
		return result;
	};
	mPercent = new QLabel;
	mPercent->setAlignment(Qt::AlignCenter);
	mPercent->setMinimumWidth(mPercent->fontMetrics().horizontalAdvance("1600 %") + 8);
	zoom->addWidget(button(QString(QChar(0x2212)), tr("Smaller, also with the mouse wheel"), QKeySequence("Ctrl+-"), [this] { mPicture->setZoom(mPicture->zoom() / 1.2); }));
	zoom->addWidget(mPercent);
	zoom->addWidget(button("+", tr("Larger, also with the mouse wheel"), QKeySequence("Ctrl++"), [this] { mPicture->setZoom(mPicture->zoom() * 1.2); }));
	zoom->addSpacing(8);
	zoom->addWidget(button("100 %", tr("Real size of the stored preview"), QKeySequence("Ctrl+1"), [this] { mPicture->setZoom(1.0); }));
	zoom->addWidget(button(tr("Fit"), tr("Fit into the window"), QKeySequence("Ctrl+0"), [this] { mPicture->fit(); }));
	mZoomBar->hide();

	mBar = new QWidget;
	QHBoxLayout *bar = new QHBoxLayout(mBar);
	bar->setContentsMargins(0, 0, 0, 0);
	bar->addWidget(mUseButton);
	bar->addStretch(1);
	bar->addWidget(mZoomBar);

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->addWidget(mPicture, 1);
	layout->addWidget(mStrip);
	layout->addWidget(mBar);
	layout->addStretch(0);

	connect(mStrip, &QListWidget::currentRowChanged, this, &PreviewView::showFrame);
	connect(mUse, &QAction::triggered, this, &PreviewView::useFrame);
	connect(mPicture, &PictureLabel::doubleClicked, this, &PreviewView::doubleClicked);
	connect(mPicture, &PictureLabel::zoomChanged, this, [this] { mPercent->setText(mPicture->picture().isNull() ? QString() : QString("%1 %").arg(qRound(mPicture->zoom() * 100.0))); });
	clear();
}

void PreviewView::showZoomBar()
{
	mPicture->setZoomable(true);
	mZoomBar->show();
	mBar->show();
}

void PreviewView::setEnlarge(bool enlarge)
{
	mEnlarge = enlarge;
	mPicture->setEnlarge(enlarge);
	updateHeight();
}

void PreviewView::clear()
{
	mFrames.clear();
	mTimes.clear();
	mTitle = -1;
	mEntry = 0;
	mStrip->clear();
	mStrip->hide();
	mPicture->fit();
	mPicture->setPicture(QPixmap());
	mUseButton->hide();
	mBar->setVisible(!mZoomBar->isHidden());
	mUse->setEnabled(false);
	updateHeight();
}

void PreviewView::showEntry(DataBase *db, DataBase::Id entry)
{
	clear();
	mEntry = entry;

	QSqlQuery query = db->newQuery();
	QPixmap	  photo;
	qint64	  chosen = 0;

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
			mTimes.append(preview.timeMs);
			mStrip->addItem(new QListWidgetItem(QIcon(pixmap), QString()));
		} else {
			if(preview.kind == MediaPreview::Thumb) chosen = preview.timeMs;
			photo = pixmap;		// the large one comes last
		}
	}

	if(mFrames.isEmpty()) {
		mPicture->setPicture(photo, tr("No preview"));
		updateHeight();
		return;
	}

	if(chosen > 0) mTitle = ThumbnailRecord::nearest(mTimes, chosen);
	mStrip->show();
	mUse->setIcon(Icons::get("image"));
	mUseButton->setVisible(mChoose != nullptr);
	mBar->show();
	updateTitle();
	mStrip->setCurrentRow(qMax(0, mTitle));
	mStrip->scrollToItem(mStrip->currentItem());
}

void PreviewView::updateTitle()
{
	for(int i = 0; i < mStrip->count(); i++) mStrip->item(i)->setText(((i == mTitle) ? QString(QChar(0x2605)) + ' ' : QString()) + EntryDelegate::formatDuration(mTimes.at(i)));
	mUse->setEnabled((mChoose != nullptr) && (mStrip->currentRow() >= 0) && (mStrip->currentRow() != mTitle));
}

void PreviewView::showFrame(int row)
{
	if((row < 0) || (row >= mFrames.size())) return;

	mPicture->setPicture(mFrames.at(row));
	updateTitle();
	updateHeight();
}

void PreviewView::useFrame()
{
	const int row = mStrip->currentRow();

	if((row < 0) || (mChoose == nullptr) || !mChoose(mEntry, mTimes.at(row))) return;
	mTitle = row;
	updateTitle();
}

void PreviewView::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	updateHeight();
}

void PreviewView::updateHeight()
{
	const QPixmap &picture = mPicture->picture();
	int			   height  = QWIDGETSIZE_MAX;

	if(mCompact && !picture.isNull()) {
		double scale = static_cast<double>(width()) / picture.width();
		if(!mEnlarge) scale = qMin(scale, 1.0 / devicePixelRatioF());
		height = qMax(mPicture->minimumHeight(), static_cast<int>(std::ceil(picture.height() * scale)));
	}
	if(mPicture->maximumHeight() != height) mPicture->setMaximumHeight(height);
}
