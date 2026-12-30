// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "previewview.h"

#include "appsettings.h"
#include "entrydelegate.h"
#include "icons.h"
#include "resample.h"
#include "thumbnailrecord.h"

#include <QAction>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QSqlError>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtMath>

#include <cmath>

static const double SmallestZoom = 0.05;
static const double LargestZoom	 = 16.0;

// up to this many pixels scaling well is fast enough to do it at once
static const qint64 FastPixels = 1000 * 1000;

PictureLabel::PictureLabel(QWidget *parent) : QWidget(parent), mCenter(0.5, 0.5)
{
	setMinimumSize(120, 90);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

	mSharpen = new QTimer(this);
	mSharpen->setSingleShot(true);
	mSharpen->setInterval(80);
	connect(mSharpen, &QTimer::timeout, this, [this] {
		sharpen();
		update();
	});
}

void PictureLabel::setPicture(const QPixmap &picture, const QString &text)
{
	mPicture = picture;
	mImage	 = picture.toImage();
	mSharp	 = QPixmap();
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

double PictureLabel::fittedZoom() const
{
	const QSizeF space = QSizeF(size()) * devicePixelRatioF();
	const double fitted = qMin(space.width() / mPicture.width(), space.height() / mPicture.height());

	return mEnlarge ? fitted : qMin(fitted, 1.0);
}

double PictureLabel::zoom() const
{
	if(mPicture.isNull()) return 1.0;
	return (mZoom > 0.0) ? mZoom : fittedZoom();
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

	mZoom = qBound(SmallestZoom, zoom, qMax(LargestZoom, fittedZoom()));		// a tiny picture is larger when it fits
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

	const auto isSharp = [this] { return !mSharp.isNull() && (mSharpFor == target()) && (mSharpSize == size()) && (mSharp.devicePixelRatio() == devicePixelRatioF()); };
	const QSizeF space = target().intersected(QRectF(rect())).size() * devicePixelRatioF();
	if(!isSharp() && (space.width() * space.height() <= FastPixels)) sharpen();
	if(isSharp()) {
		painter.drawPixmap(mSharpAt, mSharp);
		return;
	}

	// large: quickly for now, well as soon as it rests
	mSharpen->start();
	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	painter.drawPixmap(target(), mPicture, QRectF(mPicture.rect()));
}

// Scales the visible part to the pixels of the screen
void PictureLabel::sharpen()
{
	mSharp = QPixmap();
	if(mPicture.isNull()) return;

	const double ratio = devicePixelRatioF();
	const QRectF shown = target();
	// starts at a whole pixel, or 100 % would be blurred
	const QPointF corner(std::round(shown.x() * ratio), std::round(shown.y() * ratio));
	const QSizeF  full(shown.width() * ratio, shown.height() * ratio);
	const QRect	  whole(corner.toPoint(), QSize(qMax(1, qRound(full.width())), qMax(1, qRound(full.height()))));
	const QRect	  visible = whole.intersected(QRect(QPoint(0, 0), QSize(qCeil(width() * ratio), qCeil(height() * ratio))));
	if(visible.isEmpty()) return;

	const double x = mImage.width() / double(whole.width()), y = mImage.height() / double(whole.height());
	mSharp = QPixmap::fromImage(resample(mImage, QRectF((visible.x() - whole.x()) * x, (visible.y() - whole.y()) * y, visible.width() * x, visible.height() * y), visible.size()));
	mSharp.setDevicePixelRatio(ratio);
	mSharpAt   = QPointF(visible.topLeft()) / ratio;
	mSharpFor  = shown;
	mSharpSize = size();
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
	event->accept();
	if(event->angleDelta().y() == 0) return;		// to the side
	setZoom(zoom() * std::pow(1.2, event->angleDelta().y() / 120.0), event->position());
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
	mStrip->setSelectionMode(QAbstractItemView::ExtendedSelection);
	mRemove = new QAction(tr("Remove picture"), this);
	mRemove->setToolTip(tr("Removes the selected pictures from the catalog, the film itself is not changed"));
#ifdef Q_OS_MACOS
	mRemove->setShortcuts({QKeySequence(Qt::Key_Backspace), QKeySequence(Qt::Key_Delete)});		// the only one most keyboards have comes first
#else
	mRemove->setShortcut(QKeySequence::Delete);
#endif
	mRemove->setShortcutContext(Qt::WidgetShortcut);		// only in the strip
	mStrip->addAction(mRemove);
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
	mFill = new QCheckBox(tr("Enlarge small pictures"));
	mFill->setObjectName("fill");
	mFill->setToolTip(tr("Pictures smaller than the window fill it, scaled in high quality. Otherwise they are shown in their real size."));
	mFill->setFocusPolicy(Qt::NoFocus);
	zoom->insertWidget(0, mFill);
	zoom->insertSpacing(1, 8);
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
	connect(mRemove, &QAction::triggered, this, &PreviewView::removeFrames);
	connect(mStrip, &QListWidget::itemSelectionChanged, this, &PreviewView::updateTitle);
	connect(mPicture, &PictureLabel::doubleClicked, this, &PreviewView::doubleClicked);
	connect(mPicture, &PictureLabel::zoomChanged, this, [this] { mPercent->setText(mPicture->picture().isNull() ? QString() : QString("%1 %").arg(qRound(mPicture->zoom() * 100.0))); });
	clear();
}

void PreviewView::showZoomBar()
{
	mPicture->setZoomable(true);
	mFill->setChecked(AppSettings().value("enlargeInWindow", false).toBool());
	setEnlarge(mFill->isChecked());
	connect(mFill, &QCheckBox::toggled, this, [this](bool enlarge) {
		AppSettings().setValue("enlargeInWindow", enlarge);
		setEnlarge(enlarge);
		mPicture->fit();
	});
	mZoomBar->show();
	mBar->show();
}

void PreviewView::stepFrame(int step)
{
	const int row = mStrip->currentRow() + step;

	if((row < 0) || (row >= mStrip->count())) return;
	mStrip->setCurrentRow(row);
	mStrip->scrollToItem(mStrip->currentItem());
}

void PreviewView::setEnlarge(bool enlarge)
{
	mEnlarge = enlarge;
	mPicture->setEnlarge(enlarge);
	updateHeight();
}

void PreviewView::clear()
{
	{
		const QSignalBlocker block(mStrip);		// its times are gone before its rows
		mStrip->clear();
	}
	mFrames.clear();
	mTimes.clear();
	mTitle = -1;
	mEntry = 0;
	mStrip->hide();
	mPicture->fit();
	mPicture->setPicture(QPixmap());
	mUseButton->hide();
	mBar->setVisible(!mZoomBar->isHidden());
	mUse->setEnabled(false);
	mRemove->setEnabled(false);
	updateHeight();
}

bool PreviewView::Pictures::load(DataBase *db, DataBase::Id source)
{
	QSqlQuery query = db->newQuery();

	*this = Pictures();
	ThumbnailRecord::prepareFullSelectQueryByEntry(query, source);
	if(!query.exec()) return false;
	while(query.next()) {
		ThumbnailRecord record(db);
		record.setFromQuery(query);
		const MediaPreview &preview = record.getPreview();
		const QImage		image	= QImage::fromData(preview.jpeg);
		if(preview.kind == MediaPreview::Frame) {
			frames.append(image);
			times.append(preview.timeMs);
		} else {
			if(preview.kind == MediaPreview::Thumb) chosen = preview.timeMs;
			photo = image;		// the large one comes last
		}
	}

	return !query.lastError().isValid();
}

void PreviewView::showPictures(DataBase::Id entry, const Pictures &pictures)
{
	clear();
	mEntry = entry;

	for(qsizetype i = 0; i < pictures.frames.size(); i++) {
		mFrames.append(QPixmap::fromImage(pictures.frames.at(i)));
		mTimes.append(pictures.times.at(i));
		mStrip->addItem(new QListWidgetItem(QIcon(mFrames.constLast()), QString()));
	}
	if(mFrames.isEmpty()) {
		mPicture->setPicture(QPixmap::fromImage(pictures.photo), tr("No preview"));
		updateHeight();
		return;
	}

	const qint64 chosen = pictures.chosen;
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
	const qsizetype selected = mStrip->selectedItems().size();
	mRemove->setEnabled((mRemover != nullptr) && (selected > 0) && (selected < mStrip->count()));		// one has to stay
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

	if((row < 0) || (mChoose == nullptr)) return;
	mTitle = row;
	updateTitle();
	mChoose(mEntry, mTimes.at(row));
}

void PreviewView::setRemover(const RemoveFunction &remove)
{
	mRemover = remove;
	mRemove->setVisible(remove != nullptr);
}

void PreviewView::addStripAction(QAction *action)
{
	mStrip->addAction(action);
}

void PreviewView::removeFrames()
{
	QList<qint64> keep;

	if(!mRemove->isEnabled()) return;
	for(int i = 0; i < mStrip->count(); i++) if(!mStrip->item(i)->isSelected()) keep << mTimes.at(i);
	mRemove->setEnabled(false);		// until the catalog has done it
	mRemover(mEntry, mTimes, keep);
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
