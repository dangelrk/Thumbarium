// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "database.h"
#include "mediareader.h"
#include "recordbase.h"

class SettingsRecord : public RecordBase
{
	public:
		SettingsRecord(DataBase *database) : RecordBase(database) { setValues(MediaSettings()); }

		MediaSettings values() const;
		void		  setValues(const MediaSettings &values);

		static const QString &getTableDefinition() { return mTableDefinition; }
		static void prepareFullSelectQuery(QSqlQuery &query);

		void prepareInsertQuery(QSqlQuery &query) const override;
		void prepareUpdateQuery(QSqlQuery &query) const override;
		void prepareRemoveQuery(QSqlQuery &query) const override;
		void prepareSelectQuery(QSqlQuery &query) const override;
		void prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const override;

		void setFromQuery(QSqlQuery &query) override;

		inline int  getThumbSize() const { return mThumbSize; }
		inline int  getPreviewSize() const { return mPreviewSize; }
		inline int  getQuality() const { return mQuality; }
		inline int  getFrameSize() const { return mFrameSize; }
		inline int  getFramesPerVideo() const { return mFramesPerVideo; }
		inline int  getDocumentSize() const { return mDocumentSize; }

		inline void setThumbSize(int value) { mThumbSize = value; mChanged = true; }
		inline void setPreviewSize(int value) { mPreviewSize = value; mChanged = true; }
		inline void setQuality(int value) { mQuality = value; mChanged = true; }
		inline void setFrameSize(int value) { mFrameSize = value; mChanged = true; }
		inline void setFramesPerVideo(int value) { mFramesPerVideo = value; mChanged = true; }
		inline void setDocumentSize(int value) { mDocumentSize = value; mChanged = true; }

		inline void setNewId(DataBase::Id newId) override { Q_UNUSED(newId) }
		inline void clear() override {}

	private:
		int  mThumbSize;
		int  mPreviewSize;
		int  mQuality;
		int  mFrameSize;
		int	 mFramesPerVideo;
		int	 mDocumentSize;

		static const QString mTableDefinition;

		void prepareFields(QSqlQuery &query) const;
};
