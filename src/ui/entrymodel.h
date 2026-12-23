// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QRegularExpression>
#include <QAbstractListModel>
#include <QCache>
#include <QDate>
#include <QPixmap>

#include "database.h"
#include "entryrecord.h"

// The files of a folder, optionally with everything below it, filtered and
// sorted. Holds names and data of all files, but loads thumbnails only when
// they are shown.
class EntryModel : public QAbstractListModel
{
	Q_OBJECT

	public:
		struct Item {
			DataBase::Id		id	   = 0;
			DataBase::Id		folder = 0;
			QString				name;
			FileType::Generic	type	 = FileType::GT_UNKNOWN;
			qint64				size	 = 0;
			qint64				time	 = 0;		// taken, or else last modified
			qint64				duration = 0;		// ms
			int					width	 = 0;
			int					height	 = 0;
			QString				codec;
			EntryRecord::Status status	 = EntryRecord::ES_OK;
		};
		enum SortKey {
			SortName,
			SortDate,
			SortSize,
			SortType,
			SortDuration
		};
		enum TypeFilter {
			AllFiles,
			PhotosAndFilms,
			Photos,
			Films,
			Music,
			Documents,
			Unreadable
		};
		struct Filter {
			QString	   text;
			bool	   regex = false;		// "text" is a regular expression
			TypeFilter type = AllFiles;
			QString	   fileType;	// like "JPG", empty: all
			QDate	   from;		// invalid: no limit
			QDate	   to;
		};
		enum Role {
			ItemRole = Qt::UserRole
		};

		// File types in the whole catalog, by name
		struct FileTypes {
			QStringList media;
			QStringList other;
		};

		explicit EntryModel(QObject *parent = nullptr);

		static FileTypes fileTypes(DataBase *db);

		void setDataBase(DataBase *db);
		void setFolder(DataBase::Id folder, bool recursive);
		void setFilter(const Filter &filter);
		// what is wrong with the regular expression, empty if nothing is
		QString filterError() const;
		// asks the catalog only for another folder or if "fresh"
		bool load(DataBase::Id folder, bool recursive, const Filter &filter, bool fresh);
		void setSorting(SortKey key, Qt::SortOrder order);
		void takeFilter(const Filter &filter);
		bool reload();		// false if the catalog cannot be read

		const Item &item(int row) const { return mAll.at(mVisible.at(row)); }
		int			rowOf(DataBase::Id id) const;
		void		thumbChanged(DataBase::Id id);
		int			totalCount() const { return static_cast<int>(mAll.size()); }

		int		 rowCount(const QModelIndex &parent = QModelIndex()) const override;
		QVariant data(const QModelIndex &index, int role) const override;

	private:
		DataBase	 *mDB		= nullptr;
		DataBase::Id  mFolder	= 0;
		bool		  mRecursive = false;
		Filter		  mFilter;
		QRegularExpression mPattern;
		SortKey		  mSortKey	 = SortName;
		Qt::SortOrder mSortOrder = Qt::AscendingOrder;
		QList<Item>	  mAll;
		QList<int>	  mVisible;
		mutable QCache<DataBase::Id, QPixmap> mThumbs;

		void apply();
		bool matches(const Item &item) const;
};

Q_DECLARE_METATYPE(EntryModel::Item)
