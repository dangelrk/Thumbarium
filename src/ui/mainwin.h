// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QMainWindow>

#include "detailpanel.h"
#include "entrydelegate.h"
#include "entrymodel.h"
#include "scanjob.h"

class ProgressWin;
class QComboBox;
class QDateEdit;
class QCheckBox;
class QLabel;
class QLineEdit;
class QListView;
class QSlider;
class QSplitter;
class QStandardItem;
class QStandardItemModel;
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

	protected:
		void closeEvent(QCloseEvent *event) override;
		void changeEvent(QEvent *event) override;

	private slots:
		void newCatalog();
		void openCatalog();
		void addMedium();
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
		void showPreview();
		void openOriginal();
		void openFolder();
		void jobFinished();

	private:
		DataBase			 *mDB = nullptr;
		Job					 *mJob = nullptr;
		ProgressWin			 *mProgress = nullptr;
		std::function<void()> mJobFinished;
		bool				  mCloseAfterJob = false;

		QStandardItemModel	 *mFolders;
		EntryModel			 *mEntries;
		EntryDelegate		 *mDelegate;
		QTreeView			 *mTree;
		QListView			 *mList;
		DetailPanel			 *mDetail;
		QSplitter			 *mSplitter;
		QLabel				 *mHint;
		QLabel				 *mCount;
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
		QAction *mRecursive, *mDescending, *mShowTags, *mEnlarge, *mTagColors, *mStatistics, *mPreview, *mOpenOriginal, *mOpenFolder;

		void		 createActions();
		bool		 mChooseFolder = false;		// the user wants another one than the job has
		bool		 openCatalogFile(DataBase *db, const QString &title);
		void		 createWidgets();
		void		 updateIcons();
		void		 updateActions();
		void		 updateCount();
		void		 updateOrder();
		void		 loadFolders();
		void		 loadFileTypes();
		void		 loadEntries(bool stay, bool fresh);
		void		 restoreEntry(DataBase::Id entry, int scrolled);
		void		 setThumbSize(int size);
		bool		 chooseThumb(DataBase::Id entry, qint64 ms);
		void		 refresh(DataBase::Id medium, const QString &name, bool retryFailed, bool chooseFolder = false);
		DataBase::Id currentFolder() const;
		DataBase::Id currentMedium(QString *name = nullptr) const;
		QString		 originalPath(const EntryModel::Item &item, bool folderOnly);
		ScanJob::Decision confirmRefresh(const QString &name, const ScanJob::Summary &summary);
};
