// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"
#include "job.h"

// Removes a medium from the catalog (never from the disk) and gives the space
// back. Cancelling the removal undoes it completely, except for very large media:
// these are removed in portions, and what is gone by then stays gone.
class RemoveJob final : public Job
{
	Q_OBJECT

	public:
		RemoveJob(const QString &catalog, DataBase::Id medium, QObject *parent = nullptr) : Job(parent), mCatalog(catalog), mMedium(medium) {}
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
		int			 mPortion = 100000;		// files in one transaction
};

// Shrinks the catalog file. May be cancelled at any time, except while it converts
// a catalog of an older version to larger pages, see setConvert().
class CompactJob final : public Job
{
	Q_OBJECT

	public:
		CompactJob(const QString &catalog, QObject *parent = nullptr) : Job(parent), mCatalog(catalog) {}
		~CompactJob() override { stop(); }

		// Larger pages make a catalog on a network drive several times faster. Writes
		// the whole file anew.
		void		setConvert(bool convert) { mConvert = convert; }
		static bool canConvert(DataBase &db);

		QString title() const override { return tr("Compacting catalog"); }

	protected:
		Result work() override;

	private:
		QString mCatalog;
		bool	mConvert = false;
};
