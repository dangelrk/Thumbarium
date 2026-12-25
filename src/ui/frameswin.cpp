// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "frameswin.h"

#include "appsettings.h"
#include "entrydelegate.h"
#include "icons.h"
#include "videoreader.h"

#include <QDialogButtonBox>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
#include <QThread>
#include <QVBoxLayout>

static const int MostPictures = 200;		// for one film

FramesWin::FramesWin(const QString &name, const MediaSettings &settings, const PathFunction &path, const SaveFunction &save, QWidget *parent) : QDialog(parent), mSettings(settings), mPath(path), mSave(save)
{
	setWindowTitle(tr("Pictures of \"%1\"").arg(name));
	setWindowFlag(Qt::WindowMaximizeButtonHint);
	resize(980, 700);
	restoreGeometry(AppSettings().value("framesGeometry").toByteArray());
	connect(this, &QDialog::finished, this, [this] { AppSettings().setValue("framesGeometry", saveGeometry()); });

	QLabel *note = new QLabel(tr("Ticked pictures stay in the catalog, all others are removed from it. The film itself is not changed."));
	note->setWordWrap(true);

	mOld = list("oldFrames");
	mNew = list("newFrames");
	const auto ticks = [this](QListWidget *list, const QString &title) {
		QHBoxLayout *line = new QHBoxLayout;
		QLabel		*text = new QLabel(title);
		QFont		 bold = text->font();
		bold.setBold(true);
		text->setFont(bold);
		line->addWidget(text);
		line->addStretch(1);
		for(const bool on : {true, false}) {
			QPushButton *button = new QPushButton(on ? tr("Tick all") : tr("Tick none"));
			button->setAutoDefault(false);
			connect(button, &QPushButton::clicked, list, [list, on] { for(int i = 0; i < list->count(); i++) list->item(i)->setCheckState(on ? Qt::Checked : Qt::Unchecked); });
			line->addWidget(button);
		}
		return line;
	};

	mCount = new QSpinBox;
	mCount->setRange(1, 50);
	mCount->setValue(qBound(1, settings.framesPerVideo, 50));
	mMore = new QPushButton(Icons::get("film"), tr("Read more pictures"));
	mMore->setObjectName("moreFrames");
	mMore->setToolTip(tr("Reads pictures at other places of the film, its medium has to be connected"));
	mMore->setAutoDefault(false);
	connect(mMore, &QPushButton::clicked, this, [this] {
		if(isReading()) stopReading();
		else			readMore();
	});
	mState = new QLabel;
	mState->setWordWrap(true);
	QHBoxLayout *more = new QHBoxLayout;
	more->addWidget(mCount);
	more->addWidget(mMore);
	more->addWidget(mState, 1);

	mButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(mButtons, &QDialogButtonBox::accepted, this, &FramesWin::accept);
	connect(mButtons, &QDialogButtonBox::rejected, this, &FramesWin::reject);

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->addWidget(note);
	layout->addLayout(ticks(mOld, tr("In the catalog")));
	layout->addWidget(mOld, 1);
	layout->addLayout(ticks(mNew, tr("New from the film")));
	layout->addWidget(mNew, 1);
	layout->addLayout(more);
	layout->addWidget(mButtons);

	mState->setText(tr("Reading the catalog ..."));
	update();
}

FramesWin::~FramesWin()
{
	// The thread owns everything it uses and may take a while, e.g. if the drive is gone
	if(mStop != nullptr) *mStop = true;
}

QListWidget *FramesWin::list(const QString &name)
{
	QListWidget *result = new QListWidget;

	result->setObjectName(name);
	result->setViewMode(QListView::IconMode);
	result->setMovement(QListView::Static);
	result->setResizeMode(QListView::Adjust);
	result->setIconSize(QSize(200, 130));
	result->setSpacing(6);
	result->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	result->setSelectionMode(QAbstractItemView::ExtendedSelection);
	connect(result, &QListWidget::itemChanged, this, &FramesWin::update);
	// a click anywhere on the picture, not only on the small box
	connect(result, &QListWidget::itemDoubleClicked, this, [](QListWidgetItem *item) { item->setCheckState((item->checkState() == Qt::Checked) ? Qt::Unchecked : Qt::Checked); });
	return result;
}

void FramesWin::add(QListWidget *list, const MediaPreview &frame, bool checked)
{
	QListWidgetItem *item = new QListWidgetItem(QIcon(QPixmap::fromImage(QImage::fromData(frame.jpeg))), EntryDelegate::formatDuration(frame.timeMs));

	item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
	item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
	list->addItem(item);
}

void FramesWin::setFrames(const QList<MediaPreview> &frames)
{
	mFrames = frames;
	mOld->clear();
	for(const MediaPreview &frame : frames) add(mOld, frame, true);
	mReady = true;
	mState->clear();
	update();
}

void FramesWin::update()
{
	int ticked = 0;

	for(const QListWidget *list : {mOld, mNew}) for(int i = 0; i < list->count(); i++) if(list->item(i)->checkState() == Qt::Checked) ticked++;
	mButtons->button(QDialogButtonBox::Ok)->setEnabled(mReady && !mSaving && (ticked > 0) && (ticked <= MostPictures));
	mButtons->button(QDialogButtonBox::Ok)->setToolTip((ticked == 0) ? tr("At least one picture has to stay") : (ticked > MostPictures) ? tr("A film can have up to %1 pictures").arg(MostPictures) : QString());
	mMore->setText(isReading() ? tr("Stop") : tr("Read more pictures"));
	mMore->setEnabled(mReady && !mSaving && ((mStop == nullptr) || !*mStop || !isReading()));
	mOld->setEnabled(!mSaving);
	mNew->setEnabled(!mSaving);
}

void FramesWin::readMore()
{
	if(!mReady || mSaving || isReading()) return;
	if(mFile.isEmpty()) mFile = mPath();
	if(mFile.isEmpty()) return;

	QList<qint64> known;
	for(const MediaPreview &frame : std::as_const(mFrames)) known << frame.timeMs;
	for(const MediaPreview &frame : std::as_const(mAdded))	known << frame.timeMs;

	const QPointer<FramesWin> self(this);
	const auto				  stop = std::make_shared<std::atomic<bool>>(false);
	mStop	= stop;
	mThread = QThread::create([self, stop, known, file = mFile, count = mCount->value(), settings = mSettings] {
		// "self" is only looked at in the thread of the window
		const auto deliver = [&self](const std::function<void(FramesWin *)> &work) { QMetaObject::invokeMethod(qApp, [self, work] { if(self != nullptr) work(self); }, Qt::QueuedConnection); };
		QFile	   film(file);
		QString	   error;
		if(film.open(QIODevice::ReadOnly)) {
			error = VideoReader::readFrames(&film, count, known, settings, [stop] { return stop->load(); }, [&](const MediaPreview &frame) {
				deliver([frame, stop](FramesWin *win) {
					if(win->mStop != stop) return;
					win->mAdded << frame;
					win->add(win->mNew, frame, false);
					win->mNew->scrollToBottom();
				});
			});
		} else {
			error = film.errorString();
		}
		deliver([error, stop](FramesWin *win) { if(win->mStop == stop) win->finished(error); });
	});
	connect(mThread, &QThread::finished, mThread, &QObject::deleteLater);
	mThread->start();
	mState->setText(tr("Reading the film ..."));
	update();
}

void FramesWin::stopReading()
{
	if(mStop != nullptr) *mStop = true;
	mState->setText(tr("Stopping ..."));
	update();
}

void FramesWin::finished(const QString &error)
{
	mThread = nullptr;
	if(!error.isEmpty()) mFile.clear();		// it may be somewhere else next time
	mState->setText(error);
	update();
}

void FramesWin::accept()
{
	if(!mButtons->button(QDialogButtonBox::Ok)->isEnabled()) return;

	QList<qint64>		before, keep;
	QList<MediaPreview> added;
	for(int i = 0; i < mFrames.size(); i++) {
		before << mFrames.at(i).timeMs;
		if(mOld->item(i)->checkState() == Qt::Checked) keep << mFrames.at(i).timeMs;
	}
	for(int i = 0; i < mAdded.size(); i++) if(mNew->item(i)->checkState() == Qt::Checked) added << mAdded.at(i);
	if(isReading()) stopReading();
	if(added.isEmpty() && (keep == before)) {
		QDialog::accept();
		return;
	}

	mSaving = true;
	mState->setText(tr("Writing to the catalog ..."));
	update();
	mSave(before, keep, added, [self = QPointer<FramesWin>(this)](const QString &error) {
		if(self == nullptr) return;
		self->mSaving = false;
		if(error.isEmpty()) {
			self->QDialog::accept();
			return;
		}
		self->mState->clear();
		self->update();
		QMessageBox::critical(self, self->windowTitle(), error);
	});
}

// What is being written cannot be taken back
void FramesWin::reject()
{
	if(mSaving) return;
	bool changed = false;
	for(int i = 0; mReady && (i < mOld->count()); i++) changed = changed || (mOld->item(i)->checkState() != Qt::Checked);
	for(int i = 0; mReady && (i < mNew->count()); i++) changed = changed || (mNew->item(i)->checkState() == Qt::Checked);
	if(changed) {
		QMessageBox box(QMessageBox::Question, windowTitle(), tr("Discard your choice of pictures?"), QMessageBox::Cancel, this);
		QPushButton *discard = box.addButton(tr("Discard"), QMessageBox::DestructiveRole);
		box.setDefaultButton(QMessageBox::Cancel);
		box.exec();
		if(box.clickedButton() != discard) return;
		if(mSaving) return;
	}
	if(isReading()) stopReading();
	QDialog::reject();
}
