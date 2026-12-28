// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "entrymodel.h"
#include "job.h"
#include "maplink.h"
#include "tags.h"

#include <QDir>
#include <QHash>
#include <QList>
#include <QSet>

// Writes the catalog, or a part of it, as web pages: a start page with all media, one
// page for each folder and each kind of file, one for each file, and a search. They
// need no server and load nothing from anywhere. Always into a new folder.
class HtmlExport final : public Job
{
	Q_OBJECT

	public:
		struct Options {
			QString				folder;			// where the new one is made
			QString				title;
			DataBase::Id		below = FolderRecord::TopLevel;		// only this folder and those in it
			QSet<DataBase::Id>	files;			// only these, if there are any
			bool				pages = true;	// one for each file
			bool				large = true;	// large previews and the pictures of films
			bool				positions = true;	// where photos were taken
			MapLink::Service	map	  = MapLink::None;		// ... with a link
			bool				list  = false;	// first shown as a list
			int					perPage = 240;
		};

		HtmlExport(const QString &catalog, const Options &options, QObject *parent = nullptr);
		~HtmlExport() override { stop(); }

		// The new folder in "target", with a number if there is one of this name
		static QString folderName(const QDir &target, const QString &title);

		QString title() const override { return tr("Exporting web pages"); }

		QString startPage() const { return mRoot + "/index.html"; }		// valid once finished
		int		files() const { return static_cast<int>(mFiles.size()); }

	protected:
		Result work() override;

	private:
		struct File {
			EntryModel::Item item;
			DataBase::Id	 picture = 0;		// whose it shows, 0: none
			QString			 error;
		};
		struct Folder {
			DataBase::Id	   id	  = 0;
			int				   parent = -1;		// in mFolders
			QString			   name;
			FolderRecord::Type type	  = FolderRecord::FR_FOLDER;
			QList<int>		   folders;			// sorted
			QList<int>		   files;
			qint64			   count  = 0;		// with everything below
			qint64			   size	  = 0;
			QList<DataBase::Id> pictures;		// a few, for its card
		};

		QString			mCatalog;
		Options			mOptions;
		Tags::Palette	mColors;
		QString			mRoot;
		QString			mWriteError;
		QList<File>		mFiles;
		QList<Folder>	mFolders;		// parents first
		QHash<DataBase::Id, int> mIndex;
		QSet<QString>	mDamaged;		// pictures that could not be written
		QHash<DataBase::Id, bool> mSources;		// looked at, true: has a small picture
		JobProgress		mState;

		bool	load(DataBase &db);
		bool	writeFile(DataBase &db, int file, int before, int next, QStringList &names);
		bool	write(const QString &name, const QByteArray &content);
		bool	writeOverviews();
		bool	writeList(const QString &name, const QString &heading, const QString &above, const QList<int> &files, bool places);
		QString page(const QString &heading, const QString &body, const QString &up) const;
		QString trail(int folder, const QString &up, bool withLast) const;
		QString tile(const File &file, bool place) const;
		QString card(int folder) const;
		QString tags(const EntryModel::Item &item) const;
		QString pathOf(int folder) const;
};
