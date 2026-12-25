// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QElapsedTimer>
#include <QWidget>

#include "job.h"

class QLabel;
class QProgressBar;
class QToolButton;

// Shows a running job in the status bar, or that there is something left to do.
// The catalog can be used all the time.
class JobBar : public QWidget
{
	Q_OBJECT

	public:
		explicit JobBar(QWidget *parent = nullptr);

		// "canPause": what is done stays and it goes on from there another time
		// "name": what it is about, if there may be several
		void start(Job *job, bool canPause, const QString &name = QString());
		void setWaiting(int jobs);		// after this one
		void finish();
		void offer(const QString &text, const QString &tip);		// empty: nothing
		void cancelJob();
		bool isRunning() const { return mJob != nullptr; }

		static QString formatTime(qint64 seconds);

	signals:
		void continueRequested();
		void pauseRequested();		// by the button, before the job is cancelled
		void listRequested();
		void described(const QString &text, double fraction);

	private:
		Job			 *mJob = nullptr;
		bool		  mCanPause = false;
		QLabel		 *mText;
		QProgressBar *mBar;
		QToolButton	 *mButton;		// pause, cancel or continue
		QToolButton	 *mList;		// shows all jobs
		QString		  mName;
		QString		  mShown;
		int			  mWaiting = 0;
		void		  updateText();
		QElapsedTimer mTimer;		// since the effort is known
		double		  mFirstFraction = 0.0;

		void showProgress(const JobProgress &state);
		void setText(const QString &text, const QString &tip);
};
