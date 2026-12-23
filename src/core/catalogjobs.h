// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"
#include "job.h"

// Removes a medium from the catalog (never from the disk) and gives the space
// back. Cancelling the removal undoes it completely.
class RemoveJob final : public Job
{
	Q_OBJECT

	public:
		RemoveJob(const QString &catalog, DataBase::Id medium, QObject *parent = nullptr) : Job(parent), mCatalog(catalog), mMedium(medium) {}
		~RemoveJob() override { stop(); }

		QString title() const override { return tr("Removing medium"); }

	signals:
		void removed();		// from now on the catalog no longer has it

	protected:
		Result work() override;

	private:
		QString		 mCatalog;
		DataBase::Id mMedium;
};

// Shrinks the catalog file. May be cancelled at any time.
class CompactJob final : public Job
{
	Q_OBJECT

	public:
		CompactJob(const QString &catalog, QObject *parent = nullptr) : Job(parent), mCatalog(catalog) {}
		~CompactJob() override { stop(); }

		QString title() const override { return tr("Compacting catalog"); }

	protected:
		Result work() override;

	private:
		QString mCatalog;
};
