// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "database.h"
#include "recordbase.h"

class FolderRecord : public RecordBase
{
	public:
		enum Type {
			FR_UNKNOWN = 0,
			FR_CD      = 1,
			FR_DVD     = 2,
			FR_BD      = 3,
			FR_HDD     = 4,
			FR_FOLDER  = 5,
			FR_NETWORK = 6,
			FR_FLASH   = 7,
			FR_OTHER   = 8,

			FR_ROOT   = 10000,
			FR_PARENT = 10001
		};

		static const DataBase::Id TopLevel;

		FolderRecord(DataBase *database) : RecordBase(database) {}

		// Up to "most" folders below this one that have neither files nor folders. Call
		// it again until there are none, their parents may be empty now.
		static bool removeEmpty(DataBase *db, DataBase::Id medium, int most, int &removed);

		// Only in the catalog, for a folder that has another name on its medium now: the next
		// refresh knows it again then. Media are renamed in their window.
		enum Renamed {
			NameChanged,
			NameTaken,		// there is another folder of this name next to it
			FolderGone		// it is not there any more, or not as it was
		};
		// False if the catalog cannot be written. "result" is valid otherwise.
		static bool rename(DataBase *db, DataBase::Id medium, DataBase::Id id, DataBase::Id parent, const QString &before, const QString &name, Renamed &result);
		// what cannot be the name of a folder on any system, empty if it is fine
		static QString nameProblem(const QString &name);

		static const QString &getTableDefinition() { return mTableDefinition; }
		static void prepareFullSelectQuery(QSqlQuery &query);
		static void prepareFullSelectQueryByParent(QSqlQuery &query, DataBase::Id parent);
		static void prepareFullSelectQueryByNameAndParent(QSqlQuery &query, const QString &name, DataBase::Id parent);

		void prepareInsertQuery(QSqlQuery &query) const override;
		void prepareUpdateQuery(QSqlQuery &query) const override;
		void prepareRemoveQuery(QSqlQuery &query) const override;
		void prepareSelectQuery(QSqlQuery &query) const override;
		void prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const override;

		void setFromQuery(QSqlQuery &query) override;

		inline DataBase::Id getId() const { return mId; }
		inline DataBase::Id getParent() const { return mParent; }
		inline const QString &getName() const { return mName; }
		inline Type getType() const { return mType; }

		inline void setNewId(DataBase::Id newId) override { mId = newId; }

		inline void setId(DataBase::Id id) { mId = id; mChanged = true; }
		inline void setParent(DataBase::Id parent) { mParent = parent; mChanged = true; }
		inline void setParent(const FolderRecord &parent) { mParent = parent.getId(); mChanged = true; }
		inline void setParent(const FolderRecord *parent) { mParent = parent->getId(); mChanged = true; }
		inline void setName(const QString &name) { mName = name; mChanged = true; }
		inline void setType(Type type) { mType = type; mChanged = true; }

		void clear() override;

	private:
		DataBase::Id mId;
		QString		 mName;
		DataBase::Id mParent;
		Type		 mType;

		static const QString mTableDefinition;

		void prepareFields(QSqlQuery &query) const;
};
