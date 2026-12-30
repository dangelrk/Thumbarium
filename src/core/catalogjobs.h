// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "catalogsettings.h"
#include "database.h"
#include "job.h"

#include <optional>

// Removes a medium from the catalog (never from the disk) and gives the space
// back. Cancelling the removal undoes it completely, except for very large media:
// these are removed in portions, and what is gone by then stays gone.
class RemoveJob final : public Job
{
	Q_OBJECT

	public:
		// "token" and "name": which one is meant, as numbers are given again after
		// another program removed something
		RemoveJob(const QString &catalog, DataBase::Id medium, const QString &token, const QString &name, QObject *parent = nullptr) : Job(parent), mCatalog(catalog), mMedium(medium), mToken(token), mName(name) {}
		~RemoveJob() override { stop(); }

		void setPortion(int files) { mPortion = files; }

		QString title() const override { return tr("Removing medium"); }

	signals:
		void removed();		// from now on the catalog no longer has it

	protected:
		Result work() override;

	private:
		QString		 mCatalog;
		DataBase::Id mMedium;
		QString		 mToken;
		QString		 mName;
		int			 mPortion = 100000;		// files in one transaction

		bool isMeant(DataBase &db, bool &same) const;
};

// After other settings: marks the files that would get larger or more pictures now, so
// that they are read again. They keep their previews until then.
class OutdateJob final : public Job
{
	Q_OBJECT

	public:
		OutdateJob(const QString &catalog, const CatalogSettings &before, const CatalogSettings &after, QObject *parent = nullptr) : Job(parent), mCatalog(catalog), mBefore(before), mAfter(after) {}
		~OutdateJob() override { stop(); }

		QString title() const override { return tr("Applying settings"); }
		qint64	files() const { return mFiles; }		// valid once finished

	protected:
		Result work() override;

	private:
		QString			mCatalog;
		CatalogSettings mBefore, mAfter;
		qint64			mFiles = 0;
};

// After other settings: makes the pictures in the catalog as small as they would be now,
// without their medium. What is done when it is cancelled stays done.
class ShrinkJob final : public Job
{
	Q_OBJECT

	public:
		// "before": only files whose settings ask for less than those did. Otherwise all:
		// what is larger than "after" says, and what gets clearly smaller with its quality,
		// as nobody knows with which one it was made
		ShrinkJob(const QString &catalog, const std::optional<CatalogSettings> &before, const CatalogSettings &after, QObject *parent = nullptr) : Job(parent), mCatalog(catalog), mBefore(before), mAfter(after) {}
		~ShrinkJob() override { stop(); }

		QString title() const override { return tr("Making previews smaller"); }
		qint64	files() const { return mFiles; }		// valid once finished

	protected:
		Result work() override;

	private:
		struct Picture;

		QString						   mCatalog;
		std::optional<CatalogSettings> mBefore;
		CatalogSettings				   mAfter;
		qint64						   mFiles = 0;

		bool take(DataBase &db, DataBase::Id entry, QList<Picture> &pictures, QList<DataBase::Id> &removed, qint64 &bytes) const;
		bool shrink(DataBase &db, const QList<DataBase::Id> &entries, qsizetype &next);
};

// Copies the catalog into a new file that is wholly encrypted, for a catalog that is not
// yet, or for another password. The new file has a name of its own until it is complete,
// then it takes the place of "target", which may be the catalog itself. From the first
// look until then nobody else can write to the catalog. This program must not have it
// open: what is written into the old file would be lost.
class EncryptJob final : public Job
{
	Q_OBJECT

	public:
		// "password": the present one, if there is any
		EncryptJob(const QString &catalog, const QString &target, const QString &password, const QString &newPassword, QObject *parent = nullptr);
		~EncryptJob() override { stop(); }

		QString title() const override { return tr("Encrypting catalog"); }

	protected:
		Result work() override;

	private:
		QString mCatalog, mTarget, mWritten;
		QString mPassword, mNewPassword;
};

// Shrinks the catalog file. May be cancelled at any time.
class CompactJob final : public Job
{
	Q_OBJECT

	public:
		CompactJob(const QString &catalog, QObject *parent = nullptr) : Job(parent), mCatalog(catalog) {}
		~CompactJob() override { stop(); }

		QString title() const override { return tr("Compacting catalog"); }

		// valid once finished, in bytes
		qint64 before() const { return mBefore; }
		qint64 after() const { return mAfter; }
		qint64 unused() const { return mUnused; }		// still in the file, if it was cancelled
		qint64 seconds() const { return mSeconds; }

	protected:
		Result work() override;

	private:
		QString mCatalog;
		qint64	mBefore = 0, mAfter = 0, mUnused = 0, mSeconds = 0;
};
