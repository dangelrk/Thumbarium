// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "database.h"
#include "entryrecord.h"
#include "entryref.h"
#include "recordbase.h"

#include "mediareader.h"

class ThumbnailRecord : public RecordBase
{
	public:
		ThumbnailRecord(DataBase *database) : RecordBase(database) {}

		static const QString &getTableDefinition() { return mTableDefinition; }
		static void prepareFullSelectQuery(QSqlQuery &query);
		static void prepareFullSelectQueryByEntry(QSqlQuery &query, DataBase::Id entry, int count = -1);

		void prepareInsertQuery(QSqlQuery &query) const override;
		void prepareUpdateQuery(QSqlQuery &query) const override;
		void prepareRemoveQuery(QSqlQuery &query) const override;
		void prepareSelectQuery(QSqlQuery &query) const override;
		void prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const override;

		void setFromQuery(QSqlQuery &query) override;

		inline DataBase::Id getId() const { return mId; }
		inline DataBase::Id getEntry() const { return mEntry; }
		inline const QByteArray &getImageData() const { return mPreview.jpeg; }

		inline void setNewId(DataBase::Id newId) override { mId = newId; }

		inline void setId(DataBase::Id id) { mId = id; mChanged = true; }
		inline void setEntry(DataBase::Id entry) { mEntry = entry; mChanged = true; }
		inline void setEntry(const EntryRecord &entry) { mEntry = entry.getId(); mChanged = true; }
		inline void setEntry(const EntryRecord *entry) { mEntry = entry->getId(); mChanged = true; }
		inline const MediaPreview &getPreview() const { return mPreview; }
		inline void setPreview(const MediaPreview &preview) { mPreview = preview; mChanged = true; }

		void clear() override;

		// The thumbnail of a film is chosen automatically, or by the user: then it
		// carries the time of its picture, which is always above zero. nearest()
		// gives the index of the best match for a time.
		static int			nearest(const QList<qint64> &times, qint64 ms);
		static MediaPreview thumbFrom(const MediaPreview &frame, qint64 ms, const MediaSettings &settings);
		static bool			chooseFrame(DataBase *db, DataBase::Id entry, qint64 ms);

		// Puts other pictures into a film: of the ones it has, whose times are "before",
		// those at the times "keep" remain. In a transaction. False: the catalog cannot be written.
		enum Outcome {
			Replaced,
			Changed,		// not what the user saw, nothing was done
			Nothing			// not one picture would remain
		};
		static bool replaceFrames(DataBase *db, const EntryRef &entry, const QList<qint64> &before, const QList<qint64> &keep, const QList<MediaPreview> &added, Outcome &outcome);

		bool loadByEntry(DataBase::Id entry);

		// what is stored in "image": the JPEG, encrypted if the catalog is
		static QByteArray stored(const DataBase *db, DataBase::Id entry, MediaPreview::Kind kind, int position, const QByteArray &jpeg);
		static QByteArray jpeg(const DataBase *db, DataBase::Id entry, MediaPreview::Kind kind, int position, const QByteArray &stored);

	private:
		DataBase::Id mId;
		DataBase::Id mEntry;
		MediaPreview mPreview;

		static const QString mTableDefinition;

		void prepareFields(QSqlQuery &query) const;
};
