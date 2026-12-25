// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "entryref.h"
#include "job.h"
#include "mediumrecord.h"

#include <QElapsedTimer>
#include <QHash>
#include <QList>

#include <optional>

// Renames, copies or deletes the originals. Everything else in Thumbarium only reads
// them. A file is only touched if it is certain that it is the one in the catalog: its
// medium was found once and without doubt, and size and time have not changed.
class OriginalJob final : public Job
{
	Q_OBJECT

	public:
		struct File {
			EntryRef ref;
			qint64	 size	  = 0;		// as the user saw them
			qint64	 modified = 0;
		};
		enum Action {
			Rename,			// the first file only
			Copy,
			Trash,
			Delete			// for good
		};

		// "target": the new name, or the folder for copies
		OriginalJob(const QString &catalog, Action action, const QList<File> &files, const QString &target = QString(), QObject *parent = nullptr) : Job(parent), mCatalog(catalog), mAction(action), mFiles(files), mTarget(target) {}
		~OriginalJob() override { stop(); }

		QString title() const override;

		// valid once finished
		int				   done() const { return mDone; }
		const QStringList &problems() const { return mProblems; }		// "a.jpg: why"
		const QList<File> &withoutTrash() const { return mWithoutTrash; }	// still there, there is no bin for them

	protected:
		Result work() override;

	private:
		struct Medium {
			QString root;		// where it is now
			QString problem;	// why it cannot be used
			QElapsedTimer seen;	// when it was there
			MediumRecord now;	// as it was found
		};

		QString		mCatalog;
		Action		mAction;
		QList<File> mFiles;
		QString		mTarget;
		int			mDone = 0;
		QStringList mProblems;
		QList<File> mWithoutTrash;
		QHash<DataBase::Id, Medium> mMedia;
		DataBase::Id mCurrent = 0;		// medium of the file
		QHash<QString, qint64> mRooms;	// in the recycle bins

		QString pathOf(DataBase &db, const File &file, QString &problem);
		bool	isThere(const Medium &medium) const;
		QString rename(DataBase &db, const File &file, const QString &path);
		std::optional<bool> isSameContent(DataBase &db, const File &file, const QString &path) const;
		QString trash(DataBase &db, const File &file, const QString &path);
		QString remove(DataBase &db, const File &file, const QString &path);
};
