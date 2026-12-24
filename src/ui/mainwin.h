// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QMainWindow>

#include "detailpanel.h"
#include "entrydelegate.h"
#include "entrymodel.h"
#include "foldermodel.h"
#include "jobbar.h"
#include "scanjob.h"

#include <QElapsedTimer>
#include <QSet>

#include <memory>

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

		EntryModel *entries() const { return mEntries; }
		bool		isLoading() const { return mFoldersLoading || mEntries->isBusy(); }

	protected:
		void closeEvent(QCloseEvent *event) override;
		void changeEvent(QEvent *event) override;

	private slots:
		void newCatalog();
		void openCatalog();
		void addMedium();
		void continueReading();
		void refreshMedium();
		void retryFailed();
		void editMedium();
		void removeMedium();
		void showMediumStatistics();
		void importCdCat();
		void compactCatalog();
		void editTagColors();
		void showStatistics();
		void editSettings();
		void changePassword();
		void about();

		void folderChanged();
		void filterChanged();
		void sortingChanged();
		void entryChanged();
		void activate();
		void showPreview();
		void goUp();
		void openOriginal();
		void openFolder();
		void jobFinished();

	private:
		DataBase			 *mDB = nullptr;
		Job					 *mJob = nullptr;
		std::function<void()> mJobFinished;
		bool				  mCloseAfterJob = false;

		// One for each purpose, so that nothing waits for something slow. The window
		// itself uses mDB only when the user changes something.
		struct Readers {
			explicit Readers(const QString &file) : list(file), thumbs(file), detail(file), folders(file), slow(file) {}

			CatalogReader list, thumbs, detail, folders;
			CatalogReader slow;		// file types and the like
		};
		std::unique_ptr<Readers> mReaders;

		// a medium that is not read to the end
		struct Unfinished {
			DataBase::Id medium = 0;
			qint64		 files	= 0;
			bool		 names	= false;	// even names are missing
		};
		QList<Unfinished> mUnfinished;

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
		QLabel				 *mCount;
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

		QAction *mNew, *mOpen, *mAdd, *mRefresh, *mRetry, *mEdit, *mMediumStatistics, *mRemove, *mImport, *mCompact, *mSettings, *mPassword, *mQuit, *mAbout;
		QAction *mUp, *mDescending, *mShowTags, *mEnlarge, *mTagColors, *mStatistics, *mPreview, *mOpenOriginal, *mOpenFolder;

		void		 createActions();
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
		int					mKeepScroll	 = 0;
		EntryRecord::Status mDetailStatus = EntryRecord::ES_OK;

		void		 loadUnfinished();
		void		 treeLoaded(const FolderTreePointer &tree, bool another);
		void		 announceNews();
		void		 showNews();
		void		 keepPlace();
		void		 restorePlace();
		void		 listLoaded(bool quietly);
		void		 unreachable();
		void		 updateInfo();
		bool		 checkCatalog();
		bool		 mChooseFolder = false;		// the user wants another one than the job has
		bool		 openCatalogFile(DataBase *db, const QString &title);
		void		 createWidgets();
		void		 updateIcons();
		void		 updateActions();
		void		 updateCount();
		void		 updateOrder();
		void		 loadFolders(bool another = false);
		void		 loadFileTypes();
		void		 loadEntries(Loading loading);
		void		 setThumbSize(int size);
		void		 chooseThumb(DataBase::Id entry, qint64 ms);
		void		 refresh(DataBase::Id medium, const QString &name, bool retryFailed, bool chooseFolder = false, bool contentOnly = false);
		DataBase::Id currentFolder() const;
		DataBase::Id currentMedium(QString *name = nullptr) const;
		QString		 originalPath(const EntryModel::Item &item, bool folderOnly);
		ScanJob::Decision confirmRefresh(const QString &name, const ScanJob::Summary &summary);
};
