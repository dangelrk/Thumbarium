// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "database.h"
#include "folderrecord.h"
#include "recordbase.h"
#include "filetype.h"

class EntryRecord : public RecordBase
{
	public:
		EntryRecord(DataBase *database) : RecordBase(database) {}

		static const QString &getTableDefinition() { return mTableDefinition; }
		static void prepareFullSelectQuery(QSqlQuery &query);
		static void prepareFullSelectQueryByFolder(QSqlQuery &query, DataBase::Id parent);

		void prepareInsertQuery(QSqlQuery &query) const override;
		void prepareUpdateQuery(QSqlQuery &query) const override;
		void prepareRemoveQuery(QSqlQuery &query) const override;
		void prepareSelectQuery(QSqlQuery &query) const override;
		void prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const override;

		void setFromQuery(QSqlQuery &query) override;

		inline DataBase::Id getId() const { return mId; }
		inline DataBase::Id getFolder() const { return mFolder; }
		inline const QString &getFileName() const { return mFileName; }
		inline FileType::Generic getGenericType() const { return mGenericType; }
		inline FileType::Specific getSpecificType() const { return mSpecificType; }
		inline qint64 getFileSize() const { return mFileSize; }

		inline void setNewId(DataBase::Id newId) override { mId = newId; }

		inline void setId(DataBase::Id id) { mId = id; mChanged = true; }
		inline void setFolder(DataBase::Id folder) { mFolder = folder; mChanged = true; }
		inline void setFolder(const FolderRecord &folder) { mFolder = folder.getId(); mChanged = true; }
		inline void setFolder(const FolderRecord *folder) { mFolder = folder->getId(); mChanged = true; }
		inline void setFileName(const QString &filename) { mFileName = filename; mChanged = true; }
		inline void setGenericType(FileType::Generic generictype) { mGenericType = generictype; mChanged = true; }
		inline void setSpecificType(FileType::Specific specifictype) { mSpecificType = specifictype; mChanged = true; }
		inline void setFileSize(qint64 value) { mFileSize = value; mChanged = true; }

		void clear() override;

	private:
		DataBase::Id		 mId;
		QString				 mFileName;
		DataBase::Id		 mFolder;
		FileType::Generic	 mGenericType;
		FileType::Specific	 mSpecificType;
		qint64				 mFileSize;

		static const QString mTableDefinition;

		void prepareFields(QSqlQuery &query) const;
};
