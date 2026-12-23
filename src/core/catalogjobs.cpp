// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "catalogjobs.h"

#include <QCoreApplication>
#include <QVariant>

#include <functional>

typedef std::function<void(const JobProgress &)> ReportFunction;

static qint64 pragmaValue(DataBase &db, const QString &name)
{
	QSqlQuery query = db.newQuery();

	return (query.exec("PRAGMA " + name) && query.next()) ? query.value(0).toLongLong() : 0;
}

// Returns free pages to the file system in small steps
static bool releasePages(DataBase &db, const Job &job, const ReportFunction &report)
{
	const qint64 total = pragmaValue(db, "freelist_count");
	JobProgress	 state;

	state.step = QCoreApplication::translate("CompactJob", "Making the file smaller");
	for(qint64 left = total; (left > 0) && !job.isCancelled();) {
		state.fraction = static_cast<double>(total - left) / total;
		report(state);

		// Qt only does the first step of this statement, which frees one page.
		// Many of them in one transaction, or each would wait for the disk.
		QSqlQuery query = db.newQuery();
		if(!db.beginTransaction()) return false;
		query.prepare("PRAGMA incremental_vacuum(1)");
		for(qint64 i = qMin<qint64>(left, 2000); i > 0; i--) {
			if(!query.exec()) {
				db.rollback();
				return false;
			}
		}
		query.finish();
		if(!db.commit()) return false;

		const qint64 now = pragmaValue(db, "freelist_count");
		if(now >= left) break;
		left = now;
	}

	return true;
}

Job::Result RemoveJob::work()
{
	DataBase db;

	db.setFile(mCatalog);
	if(!db.init() || !db.open()) return fail(db.errorText());

	JobProgress state;
	state.step = tr("Removing entries");
	report(state, true);

	const QString	   error = tr("The catalog cannot be written.");
	QList<DataBase::Id> folders;
	QSqlQuery			query = db.newQuery();

	if(!db.beginTransaction()) return fail(error);

	query.prepare("WITH RECURSIVE Tree (id) AS (SELECT ? UNION ALL SELECT f.id FROM Folder f JOIN Tree t ON f.parent = t.id) SELECT id FROM Tree");
	query.addBindValue(mMedium);
	bool ok = query.exec();
	while(ok && query.next()) folders << query.value(0).toLongLong();
	query.finish();

	// folder by folder, so that it can be cancelled in between
	QSqlQuery entries = db.newQuery();
	entries.prepare("DELETE FROM Entry WHERE folder = ?");
	state.total = folders.size();
	for(qsizetype i = 0; ok && (i < folders.size()) && !isCancelled(); i++) {
		entries.bindValue(0, folders.at(i));
		ok = entries.exec();
		state.count = i + 1;
		report(state);
	}

	if(ok && !isCancelled()) {
		query.prepare("DELETE FROM Folder WHERE id = ?");
		query.addBindValue(mMedium);
		ok = query.exec();
	}

	if(isCancelled()) {
		db.rollback();
		return Cancelled;
	}
	if(!ok || !db.commit()) {
		db.rollback();
		return fail(error);
	}

	// the medium is gone now, whatever happens to the file size
	emit removed();
	releasePages(db, *this, [this](const JobProgress &progress) { report(progress); });

	return Succeeded;
}

Job::Result CompactJob::work()
{
	DataBase db;

	db.setFile(mCatalog);
	if(!db.init() || !db.open()) return fail(db.errorText());
	if(!releasePages(db, *this, [this](const JobProgress &progress) { report(progress); })) return fail(tr("The catalog cannot be written."));

	return isCancelled() ? Cancelled : Succeeded;
}
