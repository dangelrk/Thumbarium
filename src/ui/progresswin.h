// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QDialog>
#include <QElapsedTimer>

#include "job.h"

class QLabel;
class QProgressBar;
class QPushButton;

// Shows a running job. Not modal: the catalog can be browsed meanwhile.
class ProgressWin : public QDialog
{
	Q_OBJECT

	public:
		ProgressWin(Job *job, QWidget *parent = nullptr);

		static QString formatTime(qint64 seconds);

	public slots:
		void cancelJob();

	protected:
		void reject() override { cancelJob(); }		// Esc
		void closeEvent(QCloseEvent *event) override;

	private slots:
		void showProgress(const JobProgress &state);

	private:
		Job			 *mJob;
		QLabel		 *mStep;
		QLabel		 *mItem;
		QLabel		 *mCount;
		QLabel		 *mRemaining;
		QProgressBar *mBar;
		QPushButton	 *mCancel;
		QElapsedTimer mTimer;			// since the effort is known
		double		  mFirstFraction = 0.0;
};
