// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QWidget>

#include "job.h"

class QLabel;
class QProgressBar;
class QToolButton;

// Shows the running jobs in the status bar, or that there is something left to do.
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
		void rename(const Job *job, const QString &name);
		void finish(Job *job);
		void finish();			// all
		void offer(const QString &text, const QString &tip, bool canContinue = true);		// empty: nothing
		void cancelJob(Job *job = nullptr);		// none: all
		bool isRunning() const { return !mLines.isEmpty(); }

		static QString formatTime(qint64 seconds);

	signals:
		void continueRequested();
		void pauseRequested();		// by the button, before the jobs are cancelled
		void listRequested();
		void described(Job *job, const QString &text, const QString &item, const QString &details, double fraction);		// "item": the current file

	private:
		struct Line {
			Job			 *job = nullptr;
			bool		  canPause = false;
			QString		  name;
			QString		  text;
			QString		  tip;
			FileType::Generic type = FileType::GT_UNKNOWN;		// shown for a while, or nobody could read it
			QElapsedTimer typeShown;
			double		  fraction = -1.0;
			QElapsedTimer timer;		// since the effort is known
			double		  firstFraction = 0.0;
		};
		QList<Line>	  mLines;
		QLabel		 *mText;
		QProgressBar *mBar;
		QToolButton	 *mButton;		// pause, cancel or continue
		QToolButton	 *mList;		// shows all jobs
		int			  mWaiting = 0;

		Line *lineOf(const Job *job);
		void  showProgress(Job *job, const JobProgress &state);
		void  update();
		void  updateList();
		void setText(const QString &text, const QString &tip);
};
