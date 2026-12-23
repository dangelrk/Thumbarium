// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "progresswin.h"

#include <QCloseEvent>
#include <QFontMetrics>
#include <QGridLayout>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>

ProgressWin::ProgressWin(Job *job, QWidget *parent) : QDialog(parent), mJob(job)
{
	setWindowTitle(job->title());
	setMinimumWidth(480);

	mStep	   = new QLabel(tr("Starting"));
	mItem	   = new QLabel(" ");
	mCount	   = new QLabel(" ");
	mRemaining = new QLabel(" ");
	mBar	   = new QProgressBar;
	mCancel	   = new QPushButton(tr("Cancel"));

	QFont bold = mStep->font();
	bold.setBold(true);
	mStep->setFont(bold);
	mItem->setTextFormat(Qt::PlainText);
	mItem->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	mRemaining->setAlignment(Qt::AlignRight);
	mBar->setRange(0, 0);		// moving bar until the total is known

	QGridLayout *layout = new QGridLayout(this);
	layout->addWidget(mStep, 0, 0, 1, 2);
	layout->addWidget(mItem, 1, 0, 1, 2);
	layout->addWidget(mBar, 2, 0, 1, 2);
	layout->addWidget(mCount, 3, 0);
	layout->addWidget(mRemaining, 3, 1);
	layout->addWidget(mCancel, 4, 1, Qt::AlignRight);
	layout->setRowStretch(5, 1);

	connect(mCancel, &QPushButton::clicked, this, &ProgressWin::cancelJob);
	connect(job, &Job::progress, this, &ProgressWin::showProgress);
}

void ProgressWin::closeEvent(QCloseEvent *event)
{
	event->ignore();
	// Also comes when the whole program or session ends; then the main window
	// asks. Qt closes the windows in any order.
	if(event->spontaneous()) cancelJob();
	else if(parentWidget() != nullptr) QMetaObject::invokeMethod(parentWidget(), "close", Qt::QueuedConnection);
}

void ProgressWin::cancelJob()
{
	mJob->cancel();
	mCancel->setEnabled(false);
	mStep->setText(tr("Cancelling, waiting for the drive ..."));
	mRemaining->clear();
}

QString ProgressWin::formatTime(qint64 seconds)
{
	if(seconds < 60)   return tr("less than a minute");
	if(seconds < 3600) return tr("about %n minute(s)", nullptr, static_cast<int>((seconds + 30) / 60));

	return tr("about %1 h %2 min").arg(seconds / 3600).arg((seconds % 3600) / 60);
}

void ProgressWin::showProgress(const JobProgress &state)
{
	if(mJob->isCancelled()) return;

	const QLocale locale;

	mStep->setText(state.step);
	mItem->setText(mItem->fontMetrics().elidedText(state.item, Qt::ElideMiddle, mItem->width()));

	QString count = (state.total >= 0) ? tr("%1 of %2").arg(locale.toString(state.count), locale.toString(state.total)) : locale.toString(state.count);
	if(state.errors > 0) count += ", " + tr("%n unreadable", nullptr, state.errors);
	mCount->setText(count);

	double fraction = state.fraction;
	if((fraction < 0.0) && (state.total > 0)) fraction = static_cast<double>(state.count) / state.total;

	if(fraction < 0.0) {
		mBar->setRange(0, 0);
		mTimer.invalidate();
		return;
	}

	mBar->setRange(0, 1000);
	mBar->setValue(static_cast<int>(fraction * 1000));

	if(!mTimer.isValid() || (fraction < mFirstFraction)) {
		mTimer.start();
		mFirstFraction = fraction;
	}
	// an estimate needs some data first
	const double progress = fraction - mFirstFraction;
	if((mTimer.elapsed() > 5000) && (progress > 0.01)) {
		mRemaining->setText(tr("%1 left").arg(formatTime(static_cast<qint64>(mTimer.elapsed() / 1000.0 / progress * (1.0 - fraction)))));
	} else {
		mRemaining->clear();
	}
}
