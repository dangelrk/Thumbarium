// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "folderrecord.h"
#include "job.h"
#include "mediareader.h"
#include "mediumrecord.h"

#include <QHash>
#include <QStringList>

// Reads a medium into the catalog, or brings an existing one up to date.
//
// First all names go into the catalog as "pending", then the files are read in
// portions and stored portion by portion. Cancelling keeps what is done; the
// next refresh continues with whatever is still pending. The originals are
// only read.
class ScanJob final : public Job
{
	Q_OBJECT

	public:
		struct Summary {
			int added	   = 0;
			int changed	   = 0;
			int missing	   = 0;
			int unfinished = 0;			// left over from a cancelled run
			QStringList unreadable;		// folders that could not be listed
			// The content does not fit well enough to be sure that this is the
			// medium: ask before anything is overwritten
			bool doubtful	= false;
			int	 known		= 0;		// files in the catalog, without unreadable folders
			int	 recognized = 0;		// of these, on the medium with the same size and time
		};
		enum Decision {
			Cancel,
			KeepMissing,
			RemoveMissing
		};
		// called in the job's thread before a refresh changes anything
		typedef std::function<Decision(const Summary &)> ConfirmFunction;

		// new medium
		ScanJob(const QString &catalog, const QString &path, const QString &name, FolderRecord::Type type, QObject *parent = nullptr);
		// refresh of the medium with this top level folder
		ScanJob(const QString &catalog, const QString &path, DataBase::Id medium, const ConfirmFunction &confirm, QObject *parent = nullptr);
		~ScanJob() override;

		// Accept another volume than last time, e.g. after copying to a new disk.
		// Its content is compared, see Summary::doubtful.
		void setAnyVolume(bool any) { mAnyVolume = any; }

		// read damaged files again, too, e.g. after cleaning a CD
		void setRetryFailed(bool retry) { mRetryFailed = retry; }

		QString title() const override;

		// valid once finished
		const Summary &summary() const { return mSummary; }
		int			   failedFiles() const { return mState.errors; }
		DataBase::Id   medium() const { return mMedium; }

	protected:
		Result work() override;

	private:
		struct DiskFile {
			QString name;
			qint64	size	 = 0;
			qint64	modified = 0;
		};
		struct DiskFolder {
			QString			name;
			QString			path;		// relative to the medium, "" is the medium itself
			int				parent	   = -1;	// in mDisk
			bool			unreadable = false;
			QList<DiskFile> files;
		};
		struct Task {
			DataBase::Id	  id = 0;
			QString			  path;
			FileType::Generic type = FileType::GT_UNKNOWN;
		};

		QString			   mCatalog;
		QString			   mPath;
		QString			   mName;
		FolderRecord::Type mType   = FolderRecord::FR_UNKNOWN;
		DataBase::Id	   mMedium = 0;
		bool			   mIsNew  = true;
		bool			   mAnyVolume = false;
		bool			   mRetryFailed = false;
		ConfirmFunction	   mConfirm;

		Summary			   mSummary;
		JobProgress		   mState;
		QList<DiskFolder>  mDisk;
		MediumRecord	   mRecord;			// what the catalog knows of it
		bool			   mHasRecord = false;
		MediumRecord	   mVolume;			// where the files are being read from
		MediaSettings	   mSettings;
		bool			   mOptical = false;

		Result listFolders();
		Result updateCatalog(DataBase &db);
		Result readFiles(DataBase &db);

		bool	isMediumThere() const;
		QString wrongText() const;
		QString lostText() const;
		bool   collectTasks(DataBase &db, QList<Task> &tasks, QList<Task> &suspects);
		bool   setStatus(DataBase &db, const QList<Task> &tasks, int status);
		bool   store(DataBase &db, const Task &task, const MediaResult &result);
		Result readPortion(DataBase &db, const QList<Task> &tasks, int threads, bool alone, double &done, double total);
};
