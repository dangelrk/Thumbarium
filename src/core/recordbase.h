// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "database.h"

#include <QSqlQuery>

class RecordBase
{
	public:
		RecordBase(DataBase *database) : mDB(database) { mChanged = false; mNew = true; }
		virtual ~RecordBase() {}

		virtual void prepareInsertQuery(QSqlQuery &query) const = 0;
		virtual void prepareUpdateQuery(QSqlQuery &query) const = 0;
		virtual void prepareRemoveQuery(QSqlQuery &query) const = 0;
		virtual void prepareSelectQuery(QSqlQuery &query) const = 0;
		virtual void prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const = 0;

		virtual void setFromQuery(QSqlQuery &query) = 0;

		bool load(DataBase::Id id);
		bool save();
		bool remove();

		inline bool isChanged() const { return mChanged; }
		inline bool isNew()     const { return mNew;     }

		virtual void setNewId(DataBase::Id newId) = 0;
		virtual void clear() = 0;

	protected:
		DataBase	*mDB;
		bool		 mChanged;
		bool         mNew;

		inline void setIsChanged(bool state) { mChanged = state; }
		inline void setIsNew(bool state)     { mNew = state;     }

};
