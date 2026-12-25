// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QAbstractItemModel>
#include <QHash>
#include <QIcon>
#include <QSet>

#include <memory>

#include "catalogreader.h"
#include "folderrecord.h"

// All folders of the catalog, read at once and never changed: the window and the
// threads that search can use the same one.
class FolderTree
{
	public:
		struct Node {
			DataBase::Id	   id	  = FolderRecord::TopLevel;
			int				   parent = -1;		// in nodes()
			int				   row	  = 0;		// among its siblings
			FolderRecord::Type type	  = FolderRecord::FR_ROOT;
			QString			   name;
			QList<int>		   children;
		};

		FolderTree();		// only "All media"

		bool load(const CatalogReader::Reading &reading);

		const QList<Node> &nodes() const { return mNodes; }		// the first one is "All media"
		int				   find(DataBase::Id id) const { return mIndex.value(id, -1); }
		QString			   path(DataBase::Id id, const QString &separator = " / ") const;	// with the medium
		DataBase::Id	   medium(DataBase::Id id) const;		// TopLevel if it is unknown
		QString			   token(DataBase::Id medium) const { return mTokens.value(medium); }		// tells it from another one with the same number
		QSet<DataBase::Id> below(DataBase::Id id) const;		// and itself
		bool			   isSame(const FolderTree &other) const;
		// All files up to this number are in one of these folders, later ones perhaps not
		DataBase::Id	   highestFile() const { return mHighest; }

	private:
		QList<Node>				 mNodes;
		QHash<DataBase::Id, int> mIndex;
		QHash<DataBase::Id, QString> mTokens;	// of the media
		DataBase::Id			 mHighest = 0;
};
typedef std::shared_ptr<const FolderTree> FolderTreePointer;

class FolderModel : public QAbstractItemModel
{
	Q_OBJECT

	public:
		enum Role {
			IdRole = Qt::UserRole + 1,
			HitsRole		// files found in it and below, invalid if there are none
		};

		explicit FolderModel(QObject *parent = nullptr);

		void					 setTree(const FolderTreePointer &tree);
		const FolderTreePointer &tree() const { return mTree; }
		QModelIndex				 find(DataBase::Id id) const;
		void					 setHits(const QHash<DataBase::Id, qint64> &hits);		// of each folder alone
		void					 updateIcons();		// after the theme has changed

		QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
		QModelIndex parent(const QModelIndex &index) const override;
		int			rowCount(const QModelIndex &parent = QModelIndex()) const override;
		int			columnCount(const QModelIndex &parent = QModelIndex()) const override;
		QVariant	data(const QModelIndex &index, int role) const override;

	private:
		FolderTreePointer		  mTree;
		mutable QHash<int, QIcon> mIcons;

		QHash<DataBase::Id, qint64> mHits;
		QList<qint64>				mSums;		// with those below, like nodes(); empty: no hits
		void						sumUp();
};
