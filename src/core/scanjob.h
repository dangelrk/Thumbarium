// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "catalogsettings.h"
#include "drive.h"
#include "folderlisting.h"
#include "folderrecord.h"
#include "job.h"
#include "scanpart.h"
#include "mediareader.h"
#include "mediumrecord.h"

#include <QElapsedTimer>
#include <QHash>
#include <QMutex>
#include <QSet>
#include <QStringList>

#include <atomic>
#include <memory>

// Reads a medium into the catalog, or brings an existing one up to date.
//
// First all names go into the catalog as "pending", so that they can be found at
// once. Then the content is read: first of files never read before, then of those
// that have changed. Everything is stored in small portions. Whatever happens in
// between, a crash, a drive or the catalog that disappears, what is done stays
// and the next run continues with the rest. The originals are only read.
class ScanJob final : public Job
{
	Q_OBJECT

	public:
		struct Summary {
			int added	   = 0;
			int changed	   = 0;
			int missing	   = 0;
			int unfinished = 0;			// left over from a cancelled run
			int again	   = 0;			// unchanged, but read again because the user wants that
			int unwanted   = 0;			// in the catalog, but of a type that is no longer chosen
			QStringList unreadable;		// folders that could not be listed
			// The content does not fit well enough to be sure that this is the
			// medium: ask before anything is overwritten
			bool doubtful	= false;
			int	 known		= 0;		// files in the catalog, without unreadable folders
			int	 recognized = 0;		// of these, on the medium with the same size and time
		};
		enum Decision {
			Cancel		   = 0,
			KeepMissing	   = 1,		// and unwanted ones
			RemoveMissing  = 2,
			RemoveUnwanted = 4,
			RemoveBoth	   = RemoveMissing | RemoveUnwanted
		};
		// called in the job's thread before a refresh changes anything
		typedef std::function<Decision(const Summary &)> ConfirmFunction;

		// The file by which the medium was recognized is gone: is it still the same one?
		enum LostMark {
			StopRefresh = 0,		// nothing is changed
			SameMedium	= 1,		// it gets its old number again
			OtherMedium = 2,		// a copy or a replacement: a new number
			LeaveIt		= 3			// nothing is written, as if nobody could be asked
		};
		// called in the job's thread before a refresh changes anything
		// "other": there is one, but with another number
		typedef std::function<LostMark(bool other)> LostMarkFunction;
		void setLostMark(const LostMarkFunction &ask) { mAskLostMark = ask; }

		// new medium
		ScanJob(const QString &catalog, const QString &path, const QString &name, FolderRecord::Type type, QObject *parent = nullptr);
		// refresh of the medium with this top level folder
		ScanJob(const QString &catalog, const QString &path, DataBase::Id medium, const ConfirmFunction &confirm, QObject *parent = nullptr);
		~ScanJob() override;

		// New medium: which files, if not those of the catalog. A known one has it there.
		void setSelection(const std::optional<TypeSelection> &selection) { mOwnSelection = selection; }

		// Accept another volume than last time, e.g. after copying to a new disk.
		// Its content is compared, see Summary::doubtful.
		void setAnyVolume(bool any) { mAnyVolume = any; }

		// read damaged files again, too, e.g. after cleaning a CD or with a newer version
		void setRetryFailed(bool retry) { mRetryFailed = retry; }		// also those that made the program crash
		void setRetryDamaged(bool retry) { mRetryDamaged = retry; }		// without those

		// Known medium: only this of it. All other files stay as they are, also those that are
		// not read yet, and what the catalog knows of the medium itself.
		void setPart(const ScanPart &part) { mPart = part; }
		bool isPart() const { return !mPart.isEmpty(); }
		// Folders of a part whose content is known now, valid after compared()
		const QStringList &partFolders() const { return mPartFolders; }		// with all below
		bool wasListed(const QString &path) const { return mListedFolders.contains(path); }

		// only continue with the content, without looking for new files
		void setContentOnly(bool only) { mContentOnly = only; }

		// Wait until the drive or the catalog is there again, instead of failing
		void setPatient(bool patient) { mPatient = patient; }

		// The files of this folder are read next, e.g. because somebody looks at
		// it. From any thread.
		void prefer(DataBase::Id folder) { mPreferred = folder; }

		// What is read goes into the catalog this often, even if others of its portion take longer
		void setStoreInterval(int ms) { mStoreInterval = ms; }

		// The medium somebody meant, if this may start much later: until it is there, the job
		// waits, or fails if it is not patient. Another CD in the same drive is not taken for it.
		void setExpected(const MediumRecord &volume) { mExpected = volume; }
		// ... and which one of the catalog, as numbers are given again
		// "name": what it was called then, for messages
		void setToken(const QString &token, const QString &name)
		{
			mExpectedToken = token;
			mName		   = name;
		}

		// New medium: what it will be known by, if somebody has to find it after a crash
		void setNewToken(const QString &token) { mToken = token; }

		// How many files are worked on at once, 0: as it suits the drive. From any thread,
		// also while it runs. A CD always has one reader.
		void setThreads(int threads) { mThreads = threads; }
		static int mostThreads();
		// What the medium is read from, before the start
		void setDrive(Drive::Kind kind) { mChosen = kind; }
		// So many media are read right now, they share the processor. From any thread.
		void setShare(int jobs) { mShare = qMax(1, jobs); }

		// Where the medium is now, empty if it is not connected. "seen" remembers which
		// drives there were: they are searched again only after a change.
		// another disk may be in the same drive
		static bool	   isSameVolume(const MediumRecord &one, const MediumRecord &now);
		static QString findMedium(const QString &path, const MediumRecord &volume, QString &seen);

		QString title() const override;

		// It got another name in the catalog, for messages. From any thread.
		void rename(const QString &name);

		// valid once finished
		const Summary &summary() const { return mSummary; }
		int			   failedFiles() const { return mState.errors; }
		int			   retriedFiles() const { return mRetried; }		// could not be read before, and were tried again
		DataBase::Id   medium() const { return mMedium; }		// also after entered()
		const QString &token() const { return mToken; }			// the same
		bool		   isCompared() const { return mCompared; }	// all folders were listed, see Summary::unreadable
		bool		   isListed() const { return mListed; }		// only content was missing in the end

		// Before a file or its picture is removed: others may show it, too
		static bool releaseCover(DataBase &db, DataBase::Id entry, const QByteArray &newKey = QByteArray());

	signals:
		void entered();		// more names are in the catalog now
		void compared(const QStringList &unreadable);	// all folders were listed, except for these
		void stored();		// more content is in the catalog now
		// While it waits for the medium it needs no drive; the one where it is again
		void mediumAway(bool away, const QStringList &disks);
		// How to find it from now on: its place, or its number, is another one
		void mediumPlaced(const QString &path, const MediumRecord &volume);

	protected:
		Result work() override;

	private:
		// a folder of the medium, parents come before children
		struct Node {
			DataBase::Id id		= 0;		// 0: not in the catalog yet
			int			 parent = -1;		// in mNodes
			QString		 name;
			bool		 known	= false;	// was in the catalog before
			bool		 used	= false;	// in mUsed
			bool		 hidden = false;	// it or a folder above is unreadable: nobody knows what is missing there
		};
		struct NewFile {
			int					folder = 0;	// in mNodes
			FolderListing::File file;
		};
		struct ChangedFile {
			DataBase::Id		id = 0;
			int					status = 0;	// before
			FolderListing::File file;
		};
		struct Shifted {
			DataBase::Id id		= 0;
			qint64		 before = 0;
			qint64		 now	= 0;
		};
		struct NewName {
			DataBase::Id id = 0;
			QString		 name;
			QString		 before;
		};
		struct Unread {
			DataBase::Id	  id	 = 0;
			FileType::Generic type	 = FileType::GT_UNKNOWN;
			int				  status = 0;		// from now on
		};
		// Numbers may be given again after another program removed something, hence
		// what else belongs to them
		struct Missing {
			DataBase::Id id		= 0;
			DataBase::Id folder = 0;	// above it
			QString		 name;
		};
		struct Task {
			DataBase::Id	  id	 = 0;
			DataBase::Id	  folder = 0;
			QString			  name;			// in the catalog
			FileType::Generic counted = FileType::GT_UNKNOWN;	// type in the catalog, for the totals
			qint64			  size	  = 0;
			QString			  path;			// relative to the medium, which may move
			FileType::Generic type	 = FileType::GT_UNKNOWN;
			int				  status = 0;	// before, to be restored if it is not read
			QByteArray		  fingerprint = QByteArray();	// before, as in the catalog
			int				  curated	  = 0;				// how often somebody edited its pictures
			QList<qint64>	  times		  = {};				// ... and which they are
			qint64			  title		  = 0;				// the one somebody chose for the film, see ThumbnailRecord
		};
		typedef std::function<bool()> Step;
		// What is wanted directly in a folder, if only a part of the medium is refreshed.
		// Folders that are wanted as a whole have none.
		struct Wanted {
			QSet<DataBase::Id> folders, files;
		};

		Pace			   mPace;
		QElapsedTimer	   mClock;			// for it

		QString			   mCatalog;
		QString			   mPath;
		QString			   mName;			// see name()
		mutable QMutex	   mNameLock;
		FolderRecord::Type mType   = FolderRecord::FR_UNKNOWN;
		DataBase::Id	   mMedium = 0;
		bool			   mIsNew  = true;
		bool			   mAnyVolume = false;
		bool			   mRetryFailed = false;
		bool			   mRetryDamaged = false;
		int				   mRetried = 0;
		QSet<DataBase::Id> mStored;		// of the last portion, before its end
		ConfirmFunction	   mConfirm;

		Summary			   mSummary;
		JobProgress		   mState;
		QList<Node>		   mNodes;
		QList<int>		   mUsed;			// nodes to enter: only those with files, parents first
		qsizetype		   mNodesDone = 0;	// of these, in the catalog
		QList<NewFile>	   mNewFiles;
		QList<ChangedFile> mChanged;
		QList<Shifted>	   mShifted;		// the same files, but their time moved by whole hours
		QHash<int, int>	   mHours;			// by how many hours the times moved, and of how many files
		ScanPart		   mPart;
		QHash<DataBase::Id, Wanted>	  mWanted;		// by folder, down to those of mPart
		QHash<DataBase::Id, EntryRef> mPartRefs;	// of all folders in it
		QHash<DataBase::Id, EntryRef> mChosenFiles;		// files of mPart
		QSet<DataBase::Id> mWhole;					// folders of mPart
		QSet<DataBase::Id> mInside;					// these and all below
		QStringList		   mPartFolders;
		QSet<QString>	   mListedFolders;
		QSet<DataBase::Id> mAlbums;					// folders of chosen tracks
		QList<Missing>	   mAgain;			// unchanged, but the user wants them to be read
		QList<Unread>	   mUnread;			// unchanged, but there is more to know now
		QList<NewName>	   mFileNames;		// only spelled differently
		QList<NewName>	   mFolderNames;
		QList<Missing>	   mMissingFiles;
		QList<Missing>	   mMissingFolders;	// with everything below
		QList<Missing>	   mUnwanted;		// files of types that are no longer chosen
		bool			   mHiddenFiles = false;	// known files in unreadable folders

		MediumRecord	   mRecord;			// what the catalog knows of it
		bool			   mHasRecord = false;
		LostMarkFunction   mAskLostMark;
		LostMark		   mLostMark = LeaveIt;
		MediumRecord	   mVolume;			// where the files are being read from
		CatalogSettings	   mSettings;
		TypeSelection	   mSelection;		// files that go into the catalog
		std::optional<TypeSelection> mOwnSelection;
		bool			   mOptical	 = false;
		Drive::Kind		   mChosen	 = Drive::Automatic;
		Drive::Kind		   mKind	 = Drive::HardDisk;		// never Automatic
		bool			   mNetwork	 = false;
		std::shared_ptr<QMutex> mDrive;		// one reader at a time on a hard disk, of all jobs
		bool			   mInCatalog = false;	// the medium is there for certain
		QString			   mToken;				// tells it from another medium with the same number
		bool			   mGone = false;		// another program removed it from the catalog
		bool			   mBusy = false;		// another program did not let this one read or write
		bool			   mTaken = false;		// another program used the name meanwhile
		bool			   mContentOnly = false;
		bool			   mPatient		= false;
		bool			   mCompared	= false;
		bool			   mListed		= false;
		int				   mStoreInterval = 2000;
		std::atomic<int>   mThreads{0};
		std::atomic<int>   mShare{1};
		std::optional<MediumRecord> mExpected;
		QString			   mExpectedToken;
		bool			   mLost		= false;	// the last portion was not read, as the medium is gone
		std::atomic<DataBase::Id>	 mPreferred{0};
		QHash<DataBase::Id, QString> mPaths;	// of all folders, relative to the medium

		// An album has the same picture in every file, it is stored only once:
		// folder and key, and the file that has it
		typedef QPair<DataBase::Id, QByteArray> CoverKey;
		QHash<CoverKey, DataBase::Id> mCovers;
		QSet<DataBase::Id>			  mCoverFolders;	// whose covers are in mCovers

		// Every access to the catalog goes through this: tried again after a lost
		// connection, so a step must be able to run twice
		bool attempt(DataBase &db, bool writing, const Step &step);
		bool openCatalog(DataBase &db);
		int	 threads() const;
		bool loadKnown(DataBase &db, bool &found);
		bool reconnect(DataBase &db);
		bool isStillThere(DataBase &db);
		void announce(const QString &step);
		void rest(int ms);			// ends when cancelled
		void showPace(JobProgress &state) const;

		Result listFolders(DataBase &db);
		bool   compareFolder(DataBase &db, int node, const FolderListing &listing, const QString &path, QList<QPair<int, QString>> &todo);
		bool   loadPart(DataBase &db);
		bool   addMissing(DataBase &db, const Missing &folder, bool hidden);
		bool   countBelow(DataBase &db, DataBase::Id folder, int &files);
		void   forgetListing();
		Result updateCatalog(DataBase &db);
		void   addNewFile(int node, const FolderListing::File &file);
		Result remove(DataBase &db, const QString &step, const QList<Missing> &files, const QList<Missing> &folders);
		Result passOver(DataBase &db);
		Result removeEmptyFolders(DataBase &db);
		Result enterNew(DataBase &db);
		Result enterChanges(DataBase &db);
		Result finishListing(DataBase &db, bool certain);
		bool   setMark(DataBase &db, MediumRecord &medium);
		bool   wantsMark() const;		// by the settings
		QString markName() const;
		Result readFiles(DataBase &db);

		Result	catalogError();
		bool	isMediumThere() const;
		bool	waitForMedium();
		void	lookAtDrive();
		QString name() const;
		QString wrongText() const;
		QString lostText() const;
		bool   loadPaths(DataBase &db);
		bool   nextTasks(DataBase &db, const QString &where, DataBase::Id &last, double portion, QList<Task> &tasks);
		bool   setStatus(DataBase &db, const QList<Task> &tasks, int status);
		bool   loadBefore(DataBase &db, QList<Task> &tasks);
		bool   store(DataBase &db, const Task &task, const MediaResult &result);
		bool   loadCovers(DataBase &db, const QList<Task> &tasks);
		Result readShared(DataBase &db, const QList<Task> &tasks, int threads, bool alone, double &done, double total);
		Result readPortion(DataBase &db, QList<Task> tasks, int threads, bool alone, double &done, double total);
};
