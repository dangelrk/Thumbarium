// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "database.h"
#include "recordbase.h"
#include "entryrecord.h"

class VideoDetailRecord : public RecordBase
{
	public:
		VideoDetailRecord(DataBase *database) : RecordBase(database) {}

		static const QString &getTableDefinition() { return mTableDefinition; }
		static void prepareFullSelectQuery(QSqlQuery &query);
		static void prepareFullSelectQueryByEntry(QSqlQuery &query, DataBase::Id entry);

		void prepareInsertQuery(QSqlQuery &query) const override;
		void prepareUpdateQuery(QSqlQuery &query) const override;
		void prepareRemoveQuery(QSqlQuery &query) const override;
		void prepareSelectQuery(QSqlQuery &query) const override;
		void prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const override;

		void setFromQuery(QSqlQuery &query) override;

		inline DataBase::Id getId() const { return mId; }
		inline DataBase::Id getEntry() const { return mEntry; }
		inline QString		getCodec() const { return mCodec; }
		inline int			getRuntime() const { return mRuntime; }
		inline int			getWidth() const { return mWidth; }
		inline int			getHeight() const { return mHeight; }

		inline void setNewId(DataBase::Id newId) override { mId = newId; }

		inline void setId(DataBase::Id id) { mId = id; mChanged = true; }
		inline void setEntry(DataBase::Id entry) { mEntry = entry; mChanged = true; }
		inline void setEntry(const EntryRecord &entry) { mEntry = entry.getId(); mChanged = true; }
		inline void setEntry(const EntryRecord *entry) { mEntry = entry->getId(); mChanged = true; }
		inline void setCodec(const QString &codec) { mCodec = codec; mChanged = true; }
		inline void setRuntime(int runtime) { mRuntime = runtime; mChanged = true; }
		inline void setWidth(int value) { mWidth = value; mChanged = true; }
		inline void setHeight(int value) { mHeight = value; mChanged = true; }

		void clear() override;

	private:
		DataBase::Id mId;
		DataBase::Id mEntry;
		QString		 mCodec;
		int			 mRuntime;
		int			 mWidth;
		int			 mHeight;

		static const QString mTableDefinition;

		void prepareFields(QSqlQuery &query) const;
};
