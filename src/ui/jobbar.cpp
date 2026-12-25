// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "jobbar.h"

#include "icons.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QToolButton>

JobBar::JobBar(QWidget *parent) : QWidget(parent)
{
	mText	= new QLabel;
	mBar	= new QProgressBar;
	mButton = new QToolButton;
	mList	= new QToolButton;
	mList->setObjectName("jobs");
	mList->setText(tr("Jobs ..."));
	mList->hide();
	connect(mList, &QToolButton::clicked, this, &JobBar::listRequested);
	mText->setTextFormat(Qt::PlainText);
	mBar->setFixedWidth(140);
	mBar->setTextVisible(true);
	mButton->setAutoRaise(false);
	mButton->setObjectName("job");

	QHBoxLayout *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->addWidget(mText);
	layout->addWidget(mBar);
	layout->addWidget(mButton);
	layout->addWidget(mList);

	connect(mButton, &QToolButton::clicked, this, [this] {
		if(mJob == nullptr) {
			emit continueRequested();
			return;
		}
		if(mCanPause) emit pauseRequested();
		cancelJob();
	});
	hide();
}

void JobBar::setText(const QString &text, const QString &tip)
{
	mShown = text;
	updateText();
	for(QWidget *widget : {static_cast<QWidget *>(mText), static_cast<QWidget *>(mBar)}) widget->setToolTip(tip.isEmpty() ? QString() : "<span>" + tip.toHtmlEscaped().replace('\n', "<br>") + "</span>");
}

void JobBar::updateText()
{
	QString text = mShown;

	if((mJob != nullptr) && !mName.isEmpty()) text.prepend(mName + ": ");
	if((mJob != nullptr) && (mWaiting > 0))	  text += " (" + tr("%n waiting", nullptr, mWaiting) + ")";
	mText->setText(text);
}

void JobBar::setWaiting(int jobs)
{
	mWaiting = jobs;
	mList->setVisible(jobs > 0);
	updateText();
}

void JobBar::start(Job *job, bool canPause, const QString &name)
{
	mName	  = name;
	mJob	  = job;
	mCanPause = canPause;
	mTimer.invalidate();
	setText(job->title(), QString());
	mBar->setRange(0, 0);		// moving until the total is known
	mBar->show();
	mButton->setText(canPause ? tr("Pause") : tr("Cancel"));
	mButton->setToolTip(canPause ? tr("What has been read is kept") : QString());
	mButton->setEnabled(true);
	mButton->show();
	connect(job, &Job::progress, this, &JobBar::showProgress);
	show();
}

void JobBar::finish()
{
	if(mJob != nullptr) disconnect(mJob, nullptr, this, nullptr);
	mJob = nullptr;
	hide();
}

void JobBar::offer(const QString &text, const QString &tip)
{
	if(mJob != nullptr) return;

	setText(text, tip);
	mBar->hide();
	mButton->setText(tr("Continue"));
	mButton->setToolTip(tip);
	mButton->setEnabled(true);
	setVisible(!text.isEmpty());
}

void JobBar::cancelJob()
{
	if(mJob == nullptr) return;

	mJob->cancel();
	mButton->setEnabled(false);
	mBar->setRange(0, 0);
	setText(tr("Stopping, waiting for the drive ..."), QString());
	emit described(mShown, -1.0);
}

QString JobBar::formatTime(qint64 seconds)
{
	if(seconds < 60)   return tr("less than a minute");
	if(seconds < 3600) return tr("about %n minute(s)", nullptr, static_cast<int>((seconds + 30) / 60));
	if(seconds >= 48 * 3600) return tr("about %n day(s)", nullptr, static_cast<int>((seconds + 43200) / 86400));

	return tr("about %1 h %2 min").arg(seconds / 3600).arg((seconds % 3600) / 60);
}

void JobBar::showProgress(const JobProgress &state)
{
	if((mJob == nullptr) || mJob->isCancelled()) return;

	const QLocale locale;
	QStringList	  parts = {state.step};
	double		  fraction = state.fraction;

	if(state.total >= 0)	  parts << tr("%1 of %2").arg(locale.toString(state.count), locale.toString(state.total));
	else if(state.count > 0) parts << locale.toString(state.count);
	if(state.errors > 0) parts << tr("%n unreadable", nullptr, state.errors);

	if((fraction < 0.0) && (state.total > 0)) fraction = static_cast<double>(state.count) / state.total;
	if(fraction < 0.0) {
		mBar->setRange(0, 0);
		mTimer.invalidate();
	} else {
		fraction = qMin(fraction, 1.0);
		mBar->setRange(0, 1000);
		mBar->setValue(static_cast<int>(fraction * 1000));
		if(!mTimer.isValid() || (fraction < mFirstFraction)) {
			mTimer.start();
			mFirstFraction = fraction;
		}
		// an estimate needs some data first
		const double progress = fraction - mFirstFraction;
		if((mTimer.elapsed() > 5000) && (progress > 0.0005)) parts << tr("%1 left").arg(formatTime(static_cast<qint64>(mTimer.elapsed() / 1000.0 / progress * (1.0 - fraction))));
	}

	emit described(parts.join(", ") + (state.item.isEmpty() ? QString() : "\n" + state.item), fraction);
	setText(parts.join(", "), mJob->title() + (state.item.isEmpty() ? QString() : "\n" + state.item));
}
