// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "previewwin.h"

#include "appsettings.h"
#include "icons.h"

#include <QHBoxLayout>
#include <QPointer>
#include <QShortcut>
#include <QTimer>
#include <QToolButton>

PreviewWin::PreviewWin(CatalogReader *reader, const EntryModel *model, int row, const PreviewView::ChooseFunction &choose, QWidget *parent) : QDialog(parent), mReader(reader), mModel(model), mRow(row)
{
	setWindowFlag(Qt::WindowMaximizeButtonHint);
	resize(900, 700);
	restoreGeometry(AppSettings().value("previewGeometry").toByteArray());

	mView = new PreviewView;
	mView->setChooser(choose);
	mView->showZoomBar();
	const auto button = [this](const QString &icon, const QString &text, int step) {
		QToolButton *result = new QToolButton;
		result->setIcon(Icons::get(icon));
		result->setIconSize(QSize(32, 32));
		result->setToolTip(text);
		result->setAutoRaise(true);
		result->setFocusPolicy(Qt::NoFocus);
		result->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
		connect(result, &QToolButton::clicked, this, [this, step] { this->step(step); });
		return result;
	};

	QHBoxLayout *layout = new QHBoxLayout(this);
	layout->addWidget(button("chevron-left", tr("Previous (left arrow key or Page Up)"), -1));
	layout->addWidget(mView, 1);
	layout->addWidget(button("chevron-right", tr("Next (right arrow key or Page Down)"), 1));

	const auto shortcut = [this](const QKeySequence &key, int step) { connect(new QShortcut(key, this), &QShortcut::activated, this, [this, step] { this->step(step); }); };
	shortcut(Qt::Key_PageUp, -1);
	shortcut(Qt::Key_PageDown, 1);
	// also when the strip of a film has the focus: the keys do what the buttons do
	shortcut(Qt::Key_Left, -1);
	shortcut(Qt::Key_Right, 1);
	connect(new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Left), this), &QShortcut::activated, this, [this] { mView->stepFrame(-1); });
	connect(new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Right), this), &QShortcut::activated, this, [this] { mView->stepFrame(1); });
	connect(new QShortcut(Qt::Key_Escape, this), &QShortcut::activated, this, &PreviewWin::reject);
	connect(mView, &PreviewView::doubleClicked, this, &PreviewWin::accept);
	connect(this, &QDialog::finished, this, [this] { AppSettings().setValue("previewGeometry", saveGeometry()); });

	mClear = new QTimer(this);
	mClear->setSingleShot(true);
	mClear->setInterval(200);
	connect(mClear, &QTimer::timeout, mView, &PreviewView::clear);

	mAgain = new QTimer(this);
	mAgain->setSingleShot(true);
	mAgain->setInterval(3000);
	connect(mAgain, &QTimer::timeout, this, &PreviewWin::load);

	connect(model, &EntryModel::itemRefreshed, this, [this](DataBase::Id file) { if(file == mEntry) modelChanged(); });
	connect(model, &QAbstractItemModel::modelReset, this, &PreviewWin::modelChanged);

	go(row);
}

// A job may have finished meanwhile: stay with the file, whatever its row is now
void PreviewWin::modelChanged()
{
	const int row = mModel->rowOf(mEntry);

	if(row >= 0)					 go(row);
	else if(mModel->fileCount() == 0) reject();
	else							 go(qBound(mModel->folderCount(), mRow, mModel->rowCount() - 1));
}

void PreviewWin::step(int step)
{
	// folders are not shown here, they are at the top
	if(mRow + step >= mModel->folderCount()) go(mRow + step);
}

void PreviewWin::go(int row)
{
	if((row < 0) || (row >= mModel->rowCount())) return;

	const DataBase::Id before = mEntry;
	const size_t	   stamp  = mStamp;

	mRow   = row;
	mEntry = mModel->item(row).id;
	mStamp = EntryModel::stamp(mModel->item(row));
	setWindowTitle(tr("%1 (%2 of %3)").arg(mModel->item(row).name, QString::number(row + 1 - mModel->folderCount()), QString::number(mModel->fileCount())));
	if((mEntry == before) && (mStamp == stamp)) return;		// only its row has changed
	if(mEntry != before) mClear->start();
	load();
}

void PreviewWin::load()
{
	const int row = mModel->rowOf(mEntry);
	if(row < 0) return;

	const DataBase::Id entry = mEntry, source = mModel->item(row).source();
	const QPointer<PreviewWin> self(this);
	mAgain->stop();
	mReader->replace([self, entry, source](const CatalogReader::Reading &reading) {
		PreviewView::Pictures pictures;
		if(!pictures.load(&reading.db, source)) return false;
		reading.deliver([self, entry, pictures] {
			if((self == nullptr) || (self->mEntry != entry)) return;
			self->mClear->stop();
			self->mView->showPictures(entry, pictures);
		});
		return true;
	}, [self] {
		if(self != nullptr) self->mAgain->start();
	});
}
