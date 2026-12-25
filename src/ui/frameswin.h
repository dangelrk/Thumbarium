// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "mediareader.h"

#include <atomic>
#include <functional>
#include <memory>

class QDialogButtonBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QThread;

// The pictures of one film: what is ticked stays or is added, all others go. New ones
// are read from the film itself, in a thread of their own.
class FramesWin : public QDialog
{
	Q_OBJECT

	public:
		// Calls "done" later, with an empty text if everything was written
		typedef std::function<void(const QString &error)> DoneFunction;
		typedef std::function<void(const QList<qint64> &before, const QList<qint64> &keep, const QList<MediaPreview> &added, const DoneFunction &done)> SaveFunction;
		// where the film is, empty if that is unknown; the user was told why
		typedef std::function<QString()> PathFunction;

		FramesWin(const QString &name, const MediaSettings &settings, const PathFunction &path, const SaveFunction &save, QWidget *parent = nullptr);
		~FramesWin() override;

		void setFrames(const QList<MediaPreview> &frames);		// what is in the catalog
		bool isReading() const { return mThread != nullptr; }

		void accept() override;
		void reject() override;

	public slots:
		void readMore();

	private:
		MediaSettings		mSettings;
		PathFunction		mPath;
		SaveFunction		mSave;
		QString				mFile;
		QListWidget		   *mOld;
		QListWidget		   *mNew;
		QSpinBox		   *mCount;
		QPushButton		   *mMore;
		QLabel			   *mState;
		QDialogButtonBox   *mButtons;
		QList<MediaPreview> mFrames;		// in the catalog
		QList<MediaPreview> mAdded;			// read just now, in the order of mNew
		QThread			   *mThread = nullptr;
		std::shared_ptr<std::atomic<bool>> mStop;
		bool				mReady	= false;
		bool				mSaving = false;

		QListWidget *list(const QString &name);
		void add(QListWidget *list, const MediaPreview &frame, bool checked);
		void stopReading();
		void finished(const QString &error);
		void update();
};
