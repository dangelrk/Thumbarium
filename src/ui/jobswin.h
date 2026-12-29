// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "scanqueue.h"

class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTreeWidget;
class QTreeWidgetItem;

// All media that are read, wait for it or are done. Stays open next to the main window.
class JobsWin : public QDialog
{
	Q_OBJECT

	public:
		explicit JobsWin(ScanQueue *queue, QWidget *parent = nullptr);

		static int parallel();		// so many media at the same time, at most

	signals:
		void pauseRequested(quint64 number);		// 0: all
		void continueRequested(quint64 number);
		void threadsChanged(quint64 number, int threads);
		void driveChanged(quint64 number, Drive::Kind kind);
		void parallelChanged();
		void unreadableRequested(quint64 number);

	private:
		ScanQueue	*mQueue;
		QTreeWidget *mList;
		QPushButton *mPause, *mContinue, *mRemove, *mUp, *mDown, *mPauseAll, *mContinueAll, *mClear, *mUnreadable;
		QSpinBox	*mThreads, *mParallel;
		QComboBox	*mDrive;
		QLabel		*mDetails;		// of the chosen one

		quint64 current() const;
		void	fill();
		void	showOrder(QTreeWidgetItem *item, const ScanOrder &order);
		void	updateButtons();
		void	showDetails();
};
