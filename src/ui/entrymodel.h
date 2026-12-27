// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QAbstractListModel>
#include <QCache>
#include <QCollator>
#include <QDate>
#include <QHash>
#include <QPixmap>
#include <QRegularExpression>

#include "copycheck.h"
#include "catalogreader.h"
#include "duplicatechoice.h"
#include "duplicates.h"
#include "entryrecord.h"
#include "entryref.h"
#include "foldermodel.h"

#include <optional>

class QTimer;

struct EntrySearch;

// What the list shows: a folder with its subfolders and files, or, as soon as
// there is a filter, all files below it that match. The catalog is read in the
// background, a search shows what it has found so far. Thumbnails are loaded
// when they become visible.
class EntryModel : public QAbstractListModel
{
	Q_OBJECT

	public:
		struct Item {
			DataBase::Id		id	   = 0;			// of the file, or of the folder if it is one
			DataBase::Id		folder = 0;			// where the file is; a folder itself
			QString				name;
			FileType::Generic	type	 = FileType::GT_UNKNOWN;
			qint64				size	 = 0;
			qint64				time	 = 0;		// taken, or else last modified
			qint64				modified = 0;		// of the file, as the catalog has it
			qint64				duration = 0;		// ms
			int					pages	 = 0;
			int					width	 = 0;
			int					height	 = 0;
			QString				codec;
			QString				audio;				// all tracks of a film, see MediaResult
			int					marks	 = 0;		// versions of a film, see FilmTitle
			EntryRecord::Status status	 = EntryRecord::ES_OK;
			DataBase::Id		cover	 = 0;		// the file that has the picture of this one, 0: itself
			bool				isFolder = false;
			FolderRecord::Type	folderType = FolderRecord::FR_FOLDER;
			int					files	 = 0;		// episodes or tracks, only of a series or an album that is there more than once
			QStringList			missing;			// those that only other copies have
			std::optional<QCollatorSortKey> key;	// of the name, made in the background

			// only among films that are there more than once
			int					group  = 0;			// the same for all copies, 0: none
			Duplicates::Level	level  = Duplicates::Different;		// compared with the best copy
			bool				best   = false;
			bool				unsure = false;		// not read so far, or with a better picture than the best
			bool				apart  = false;		// somebody has marked it as different
			bool				shaded = false;		// every other group, as they are sorted

			EntryRef ref() const { return {id, folder, name}; }
			DataBase::Id source() const { return (cover != 0) ? cover : id; }
			// not read so far, or not to the end
			bool isWaiting() const { return !isFolder && (status != EntryRecord::ES_OK) && (status != EntryRecord::ES_FAILED); }
		};
		enum SortKey {
			SortName,
			SortDate,
			SortSize,
			SortType,
			SortDuration,
			SortResolution,
			SortAudio,
			SortCodec			// new ones at the end, the settings have the number
		};
		enum TypeFilter {
			AllFiles,
			PhotosAndFilms,
			Photos,
			Films,
			Music,
			Documents,		// also texts and office files
			Comics,
			Archives,
			Fonts,
			Unreadable,
			DuplicateFilms,	// always all copies, if one of them matches
			DuplicateSeries,	// their folders
			DuplicateAlbums,	// the same
			DuplicatePhotos		// the same content, whatever they are called
		};
		struct Filter {
			QString	   text;
			bool	   regex = false;		// "text" is a regular expression
			TypeFilter type = AllFiles;
			QString	   fileType;	// like "JPG", empty: all
			QDate	   from;		// invalid: no limit
			QDate	   to;

			bool isEmpty() const { return text.trimmed().isEmpty() && (type == AllFiles) && fileType.isEmpty() && !from.isValid() && !to.isValid(); }
			bool operator==(const Filter &other) const { return (text == other.text) && (regex == other.regex) && (type == other.type) && (fileType == other.fileType) && (from == other.from) && (to == other.to); }
		};
		enum Role {
			ItemRole = Qt::UserRole,
			PathRole,			// where a found file is
			OfflineRole			// its medium is not connected, only known of duplicate films
		};

		// File types in the whole catalog, by name
		struct FileTypes {
			QStringList media;
			QStringList other;
		};

		explicit EntryModel(QObject *parent = nullptr);
		~EntryModel() override;

		static bool fileTypes(const CatalogReader::Reading &reading, FileTypes &types);

		// All may be null, then the list is empty. They must live longer than their
		// use here: call it again before they are deleted.
		void setReaders(CatalogReader *list, CatalogReader *thumbs, CatalogReader *hits);
		void setTree(const FolderTreePointer &tree);
		void setChoice(const DuplicateChoice &choice) { mChoice = choice; }		// for the next load()
		const DuplicateChoice &choice() const { return mChoice; }
		void setOffline(const QSet<DataBase::Id> &media);

		// "quietly": what is shown stays until everything new is there
		void load(DataBase::Id folder, const Filter &filter, bool quietly = false);
		void loadMore();		// if there were too many
		void loadNew();			// files that are in the catalog only since the search
		void refresh(int first, int last);		// these rows may have been read meanwhile
		void retryThumbs();						// the catalog can be read again
		void setSorting(SortKey key, Qt::SortOrder order);
		using QAbstractItemModel::sort;
		void sort();
		void setTogether(bool together);		// copies of a film stay side by side, however they are sorted
		void setLimit(int limit) { mLimit = limit; }

		// what is wrong with the regular expression, empty if nothing is
		QString filterError() const { return mPattern.isValid() ? QString() : mPattern.errorString(); }
		// it is valid, but takes so long that the search was given up
		bool	isTooComplex() const { return mTooComplex; }
		bool	isSearch() const { return !mFilter.isEmpty(); }
		bool	isBusy() const { return mBusy; }
		bool	isSorted() const { return mSorted; }
		bool	hasMore() const { return mHasMore; }
		double	progress() const { return mProgress; }		// 0..1

		// of the films that are there more than once
		struct DuplicateSum {
			int	   groups = 0;
			qint64 spare  = 0;		// bytes, if only the best copies stay
		};
		bool		 isDuplicates() const { return (mFilter.type == DuplicateFilms) || (mFilter.type == DuplicatePhotos); }		// files
		bool		 isFolders() const { return (mFilter.type == DuplicateSeries) || (mFilter.type == DuplicateAlbums); }		// folders
		bool		 isGrouped() const { return isDuplicates() || isFolders(); }
		TypeFilter	 type() const { return mFilter.type; }
		DuplicateSum duplicateSum() const;
		// All copies of the films these files belong to, to look what is left without them
		QList<CopyCheck::File> copies(const QSet<DataBase::Id> &files) const;
		// Each of these files with all others of its group, or with each other if it is the whole group.
		// "together": to take that back, if there are several only among themselves
		QList<std::pair<EntryRef, EntryRef>> pairs(const QSet<DataBase::Id> &files, bool together = false) const;
		// Rows of all copies but the best, of these groups or of all; none that may be another film
		QList<int>	 surplus(const QSet<int> &groups) const;

		const Item &item(int row) const { return mItems.at(row); }
		int			rowOf(DataBase::Id file) const;
		int			rowOfFolder(DataBase::Id folder) const;
		static size_t stamp(const Item &item);		// another one if the file is not the same any more
		int			folderCount() const { return mFolderCount; }
		int			fileCount() const { return static_cast<int>(mItems.size()) - mFolderCount; }
		void		thumbChanged(DataBase::Id id);

		// How many files a search finds in each folder, without those below it. Of the
		// whole catalog, whatever folder is shown and however many files are listed.
		typedef QHash<DataBase::Id, qint64> Hits;
		const Hits &hits() const { return mHits; }
		bool		isCounting() const { return mCounting; }
		void		recount() { countHits(true); }		// what is searched has changed

		int		 rowCount(const QModelIndex &parent = QModelIndex()) const override;
		QVariant data(const QModelIndex &index, int role) const override;

	signals:
		void stateChanged();		// busy, sorted, number of files
		void loaded(bool quietly);	// everything is there
		void failed();				// the catalog cannot be read
		void itemRefreshed(DataBase::Id file);
		void hitsChanged();

	private:
		struct HitCount;

		CatalogReader	  *mReader = nullptr;
		CatalogReader	  *mThumbReader = nullptr;
		CatalogReader	  *mHitReader = nullptr;
		FolderTreePointer  mTree;
		DataBase::Id	   mFolder	= 0;
		Filter			   mFilter;
		QRegularExpression mPattern;
		bool			   mTooComplex = false;
		SortKey			   mSortKey	 = SortName;
		Qt::SortOrder	   mSortOrder = Qt::AscendingOrder;
		bool			   mTogether  = true;
		DuplicateChoice	   mChoice;
		QSet<DataBase::Id> mOffline;		// media
		int				   mLimit;
		int				   mShown	= 0;		// files to be shown at most
		std::shared_ptr<EntrySearch> mSearch;	// may be continued
		quint64			   mNumber	= 0;		// of the current search

		Hits					  mHits;
		std::shared_ptr<HitCount> mHitCount;	// may be continued
		Filter					  mHitFilter;	// what mHits are of, if they are duplicates
		bool					  mCounting = false;

		QList<Item>		   mItems;				// folders first
		int				   mFolderCount = 0;
		bool			   mBusy	= false;
		bool			   mSorted	= true;
		bool			   mHasMore = false;
		bool			   mStale	= false;	// still showing what was there before
		bool			   mRestart = false;	// failed before it could replace what is shown
		double			   mProgress = 0.0;
		mutable QHash<DataBase::Id, int> mRows;		// of the files, made when needed

		struct Thumb {
			QPixmap picture;
			size_t	stamp = 0;		// numbers of removed files are given again
		};
		struct Wanted {
			DataBase::Id file	= 0;
			DataBase::Id source = 0;
			size_t		 stamp	= 0;
		};
		mutable QCache<DataBase::Id, Thumb> mThumbs;
		mutable QList<Wanted> mWanted;		// thumbnails to ask for
		QList<Wanted>		  mAsked;		// not there yet
		QList<Wanted>		  mLater;		// too many for one go
		int					  mThumbFailures = 0;
		QTimer *mThumbTimer;
		QTimer *mStaleTimer;

		QList<Item> folders() const;
		bool canSearch() const { return mPattern.isValid() && !mTooComplex; }
		void start(bool quietly);
		void startDuplicates(bool quietly);
		void startSeries(bool quietly);
		void startAlbums(bool quietly);
		void startFolders(bool quietly, const std::function<bool(const CatalogReader::Reading &, const std::function<void(double)> &, QList<Item> &)> &find);
		void receive(QList<Item> items, bool first, bool finished, bool quietly, bool sorted);
		void replaceItems(const QList<Item> &items);
		void loadThumbs();
		void countHits(bool quietly);
		void countNewHits();
		void startCount(bool quietly);
};

Q_DECLARE_METATYPE(EntryModel::Item)
