// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QMainWindow>

#include "detailpanel.h"
#include "entrydelegate.h"
#include "entrymodel.h"
#include "foldermodel.h"
#include "jobbar.h"
#include "originaljob.h"
#include "scanjob.h"

#include <QElapsedTimer>
#include <QSet>

#include <memory>
#include <optional>

class QComboBox;
class QDateEdit;
class QCheckBox;
class QLabel;
class QLineEdit;
class QListView;
class QSlider;
class QSplitter;
class QTimer;
class QToolButton;
class QTreeView;
class JobsWin;
class UnreadableWin;
class ScanQueue;
struct ScanOrder;

class MainWin : public QMainWindow
{
	Q_OBJECT

	public:
		explicit MainWin(QWidget *parent = nullptr);
		~MainWin() override;

		// Opens or creates a catalog. The current one stays in use until the
		// new one works.
		// "password" encrypts a new catalog; for an existing one the user is asked.
		bool useCatalog(const QString &fileName, bool create, const QString &password = QString());
		bool startJob(Job *job, const std::function<void()> &finished = nullptr);
		// Reads a medium as soon as those before it are done
		void enqueue(const ScanOrder &order);
		const ScanQueue *queue() const { return mQueue; }
		void showJobs();

		// Writes in the background: a scan may be writing just now. "done" tells
		// whether it worked. "task" may run again after an error.
		void write(const std::function<bool(DataBase &)> &task, const std::function<void(bool)> &done);

		// at the start of the program, as the user has set it
		enum Start {
			LastCatalog	 = 0,
			FixedCatalog = 1,
			NoCatalog	 = 2
		};
		void openFirst(const QString &given = QString());

		EntryModel *entries() const { return mEntries; }
		bool		isLoading() const { return mFoldersLoading || mEntries->isBusy(); }

	protected:
		void closeEvent(QCloseEvent *event) override;
		void changeEvent(QEvent *event) override;

	private slots:
		void newCatalog();
		void openCatalog();
		void closeCatalog();
		void addMedium();
		void continueReading();
		void refreshMedium();
		void refreshFolder();
		void refreshSelected();
		void retryFailed();
		void showMediumUnreadable();
		void editMedium();
		void renameFolder();
		void removeMedium();
		void showMediumStatistics();
		void importCdCat();
		void compactCatalog();
		void editTagColors();
		void showStatistics();
		void exportPages();
		void editSettings();
		void changePassword();
		void encryptCatalog();
		void about();

		void folderChanged();
		void filterChanged();
		void sortingChanged();
		void entryChanged();
		void activate();
		void showPreview();
		void chooseDuplicates();		// which folders
		void selectSurplus();
		void markApart(bool apart);
		void nameFilms();
		void lookForMedia();			// which of the duplicate films can be deleted now
		void goUp();
		void openOriginal();
		void openFolder();
		void editDetails();
		void editFrames();
		void setEditMode(bool on);
		void renameOriginal();
		void copyOriginals();
		void deleteOriginals();

	private:
		DataBase			 *mDB = nullptr;
		class Hold;

		// Several only if they are media from the queue, everything else runs alone
		struct Active {
			Job					 *job	= nullptr;
			quint64				  order = 0;		// in the queue, 0: none
			std::function<void()> finished;
			QStringList			  disks;			// that it reads from
			bool				  away	= false;	// its medium is gone, it needs no drive now
		};
		QList<Active>		  mActive;
		bool				  mCloseAfterJob = false;
		// Until a tree with the new name is there: the details show the one from before, and
		// the folders chosen for duplicates are remembered by it
		struct Renamed {
			DataBase::Id	folder = 0;
			QString			name;
			std::shared_ptr<DuplicateChoice> choice;	// null for a medium
		};
		std::optional<Renamed> mRenamed;
		std::unique_ptr<Hold>  mRenaming;	// until a folder has its new name: a scan would look for the old one

		// One for each purpose, so that nothing waits for something slow. The window
		// itself uses mDB only when the user changes something.
		struct Readers {
			explicit Readers(const QString &file) : list(file), thumbs(file), detail(file), folders(file), slow(file), hits(file), writer(file) {}
			~Readers() { for(CatalogReader *reader : {&list, &thumbs, &detail, &folders, &slow, &hits, &writer}) reader->quit(); }

			CatalogReader list, thumbs, detail, folders;
			CatalogReader slow;		// file types and the like
			CatalogReader hits;		// how many in which folder
			CatalogReader writer;	// what the user changed
		};
		std::unique_ptr<Readers> mReaders;
		bool mAskingMedia = false;		// see lookForMedia()
		QSet<DataBase::Id> mAskedMedia;
		QElapsedTimer	   mMediaAsked;

		bool finishWrites();		// before the catalog is closed; false: the user wants to stay
		int	 mWriting = 0;			// not done yet

		// a medium that is not read to the end
		struct Unfinished {
			DataBase::Id medium = 0;
			qint64		 files	= 0;
			bool		 names	= false;	// even names are missing
			QString		 name;
		};
		QList<Unfinished> mUnfinished;
		QList<Unfinished> openMedia() const;		// of these, without those in the queue
		void			  updateOffer();

		// media that are read one after the other
		ScanQueue *mQueue;
		JobsWin	  *mJobsWin = nullptr;
		UnreadableWin *mUnreadableWin = nullptr;
		// "folders": without access, "asked": by the user and not after reading
		void showUnreadable(DataBase::Id medium, const QString &name, const QString &token, bool asked);
		void showUnseen();
		void openUnreadable(DataBase::Id medium, const QString &name, const QString &token, bool asked);
		QSet<quint64> mLooking;			// somebody looks for their media just now
		QTimer	  *mLookAgain;			// for media that are not connected
		QHash<quint64, QString> mSeen;	// the drives there were then, see ScanJob::findMedium()
		int		   mHolds = 0;			// what has to be alone: nothing starts until it is over
		bool	   mFullReload = false;		// a job is done, what it removed is to disappear
		void startNext();
		void startOrder(const ScanOrder &order);
		void findEntered();
		void findDisks(const ScanOrder &order);
		void shareProcessor();
		void run(const Active &active);
		void jobFinished(Job *job);
		Job *jobOf(quint64 order) const;
		bool isScanning() const;			// and nothing else is running
		// One question after the other, in the order of asking
		struct Question {
			std::function<void()> ask;
			std::function<bool()> isWanted;		// the job may be gone meanwhile
		};
		QList<Question> mQuestions;
		bool			mAsking = false;
		void askNext();
		bool orderFinished(const Active &active);	// true: the user is told in the list
		void pauseOrder(quint64 number);	// 0: all
		void continueOrder(quint64 number);
		bool lookAt(ScanOrder &order);		// false: the user gave up
		bool isListed() const;
		QString resultText(const ScanJob &job, bool isNew, int failed) const;

		// how the list changes
		enum Loading {
			Another,		// from the top
			Filtered,		// the selected file stays if it is still there
			Quiet			// what is shown stays until all is there
		};

		FolderModel			 *mFolders;
		EntryModel			 *mEntries;
		EntryDelegate		 *mDelegate;
		QTreeView			 *mTree;
		QListView			 *mList;
		DetailPanel			 *mDetail;
		QSplitter			 *mSplitter;
		QLabel				 *mHint;
		QLabel				 *mEditHint;		// originals can be changed
		QLabel				 *mCount;
		QString				  mCountText;	// not shown while there is a message
		QLabel				 *mInfo;		// what a search is doing, with links
		JobBar				 *mJobBar;
		QLineEdit			 *mSearch;
		QAction				 *mRegex;		// button in the search field
		QComboBox			 *mType;
		QComboBox			 *mSort;
		QToolButton			 *mOrder;
		QCheckBox			 *mUseDate;
		QDateEdit			 *mFrom;
		QDateEdit			 *mTo;
		QSlider				 *mSize;

		QMenu	*mStart;
		QAction *mNew, *mOpen, *mClose, *mAdd, *mRefresh, *mRefreshFolder, *mRefreshSelected, *mShowFailed, *mRetry, *mEdit, *mRenameFolder, *mMediumStatistics, *mJobs, *mRemove, *mImport, *mCompact, *mSettings, *mPassword, *mEncrypt, *mQuit, *mAbout;
		QAction *mUp, *mDescending, *mShowTags, *mTogether, *mChooseFolders, *mSelectSurplus, *mApart, *mTogetherAgain, *mNaming, *mEnlarge, *mTagColors, *mStatistics, *mExport, *mPreview, *mOpenOriginal, *mOpenFolder, *mDetails, *mFrames;
		QAction *mEditMode, *mRenameOriginal, *mCopyOriginals, *mDeleteOriginals;

		void		 createActions();
		void		 replaceCatalog(DataBase *db);		// nullptr: none is open then
		void		 chooseStart(int start);
		void		 updateStart();
		bool		 confirmReplace(const QString &fileName);
		QTimer		*mLive;				// shows what a job has done so far
		int			 mLiveInterval;		// ms
		QElapsedTimer mLastNews;
		QTimer		*mAgain;			// tries again to reach the catalog
		bool		 mNewNames	 = false;
		bool		 mNewContent = false;
		bool		 mFoldersLoading = false;
		bool		 mReachable	 = true;

		QSet<DataBase::Id>	mExpanded;
		bool				mAnother	 = false;	// another list comes: forget the place in this one
		DataBase::Id		mKeepEntry	 = 0;		// to be selected again
		bool				mKeepFolder	 = false;	// ... which is one
		// All that were selected. Numbers are given again: another file must never be
		// selected in place of one that was removed, the originals may be deleted next.
		struct Kept {
			DataBase::Id folder	  = 0;
			QString		 name;
			qint64		 size	  = 0;
			qint64		 modified = 0;
		};
		QHash<DataBase::Id, Kept> mKeepFiles;
		Kept				mKeepCurrent;			// what mKeepEntry was
		bool				mKeepSelected = false;	// the current one, if it is a folder
		bool				mKeepChanged = false;	// somebody has selected something else since
		bool				mKeepVisible = false;
		int					mKeepScroll	 = 0;
		DataBase::Id		mKeepTop	 = 0;		// the first one on the screen
		bool				mKeepTopFolder = false;
		int					mKeepOffset	 = 0;
		bool				mFollow		 = false;	// the user changed the list and wants to see the selected file
		bool				mReloadLater = false;	// once the search is done
		size_t				mDetailStamp = 0;

		void		 loadUnfinished();
		void		 treeLoaded(const FolderTreePointer &tree, bool another);
		void		 announceNews();
		void		 showNews();
		void		 keepPlace();
		void		 restorePlace();
		void		 selectKept(int row);
		int			 keptRow() const;
		static Kept	 keptOf(const EntryModel::Item &item) { return {item.folder, item.name, item.size, item.modified}; }
		static bool	 isKept(const Kept &before, const EntryModel::Item &item);
		static QString tooComplexText();
		int			 firstVisible() const;
		void		 sortNow(const std::function<void()> &sort);
		void		 listLoaded(bool quietly);
		void		 unreachable();
		void		 updateInfo();
		bool		 checkCatalog();
		bool		 openCatalogFile(DataBase *db, const QString &title, const QString &password, QString &error);
		void		 startEncrypting(QString target, QString password, QString newPassword);
		void		 createWidgets();
		void		 updateIcons();
		void		 updateActions();
		void		 showCount();
		void		 updateCount();
		void		 updateOrder();
		void		 loadFolders(bool another = false);
		void		 loadFileTypes();
		void		 loadEntries(Loading loading);
		void		 setThumbSize(int size);
		void		 chooseThumb(DataBase::Id entry, qint64 ms, bool reload);
		void		 nameChanged(DataBase::Id medium, DataBase::Id folder, const QString &name, const std::shared_ptr<DuplicateChoice> &choice = nullptr);
		void		 refresh(DataBase::Id medium, const QString &name, bool retryFailed, bool chooseFolder = false, bool contentOnly = false, const ScanPart &part = {});
		// other pictures for a film, "done" gets an error or nothing
		void replaceFrames(const EntryRef &entry, const QList<qint64> &before, const QList<qint64> &keep, const QList<MediaPreview> &added, const std::function<void(const QString &)> &done);
		void removeFrames(DataBase::Id entry, const QList<qint64> &before, const QList<qint64> &keep, const std::function<void()> &done = nullptr);
		// "done" gets those that have no recycle bin
		void changeOriginals(OriginalJob::Action action, const QList<OriginalJob::File> &files, const QString &target = QString(), const std::function<void(const QList<OriginalJob::File> &)> &done = nullptr);
		bool confirmDelete(const QString &question, const QString &info, const QString &button, const QList<OriginalJob::File> &files, const QString &warning);
		QList<OriginalJob::File> selectedOriginals() const;
		QList<EntryModel::Item> selectedFiles() const;
		DataBase::Id currentFolder() const;
		DataBase::Id currentMedium(QString *name = nullptr) const;
		QString		 originalPath(EntryModel::Item item, bool folderOnly);
		ScanJob::Decision confirmRefresh(const QString &name, const ScanJob::Summary &summary, bool part, bool &chooseFolder);
		ScanJob::LostMark	askLostMark(const QString &name, bool other);
		ScanJob::Decision confirmUnwanted(const QString &name, int files, ScanJob::Decision decision);
};
