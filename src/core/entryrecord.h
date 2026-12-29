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
		// stored in the catalog, never renumber
		enum Status {
			ES_OK		= 0,
			ES_PENDING	= 1,	// known, but not read yet
			ES_WORKING	= 2,	// being read; left over only after a crash
			ES_FAILED	= 3,	// unreadable, see error
			ES_SUSPECT	= 4,	// read alone after a crash; left over: this one did it
			ES_OUTDATED = 5,	// changed since it was read; keeps its previews until it is read again
			ES_PARTIAL	= 6		// a photo of which version 0.6 read only the small picture so far
		};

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
		inline qint64 getModified() const { return mModified; }
		inline Status getStatus() const { return mStatus; }
		inline const QString &getError() const { return mError; }
		inline qint64 getFileSize() const { return mFileSize; }

		inline void setNewId(DataBase::Id newId) override { mId = newId; }

		inline void setId(DataBase::Id id) { mId = id; mChanged = true; }
		inline void setFolder(DataBase::Id folder) { mFolder = folder; mChanged = true; }
		inline void setFolder(const FolderRecord &folder) { mFolder = folder.getId(); mChanged = true; }
		inline void setFolder(const FolderRecord *folder) { mFolder = folder->getId(); mChanged = true; }
		inline void setFileName(const QString &filename) { mFileName = filename; mChanged = true; }
		inline void setGenericType(FileType::Generic generictype) { mGenericType = generictype; mChanged = true; }
		inline void setModified(qint64 value) { mModified = value; mChanged = true; }
		inline void setStatus(Status value) { mStatus = value; mChanged = true; }
		inline void setFileSize(qint64 value) { mFileSize = value; mChanged = true; }

		void clear() override;

	private:
		DataBase::Id		 mId;
		QString				 mFileName;
		DataBase::Id		 mFolder;
		FileType::Generic	 mGenericType;
		qint64				 mFileSize = 0;
		qint64				 mModified = 0;		// seconds since 1970, UTC
		Status				 mStatus = ES_OK;
		QString				 mError;

		static const QString mTableDefinition;

		void prepareFields(QSqlQuery &query) const;
};
