// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "database.h"
#include "recordbase.h"

class SettingsRecord : public RecordBase
{
	public:
		SettingsRecord(DataBase *database) : RecordBase(database) {}

		static const QString &getTableDefinition() { return mTableDefinition; }
		static void prepareFullSelectQuery(QSqlQuery &query);

		void prepareInsertQuery(QSqlQuery &query) const override;
		void prepareUpdateQuery(QSqlQuery &query) const override;
		void prepareRemoveQuery(QSqlQuery &query) const override;
		void prepareSelectQuery(QSqlQuery &query) const override;
		void prepareSelectQuery(QSqlQuery &query, const DataBase::Id id) const override;

		void setFromQuery(QSqlQuery &query) override;

		inline int  getThumbnailWidth() const { return mThumbnailWidth; }
		inline int  getThumbnailHeight() const { return mThumbnailHeight; }
		inline int  getThumbnailCompression() const { return mThumbnailCompression; }
		inline bool getThumbnailAspect() const { return mThumbnailAspect; }
		inline int  getThumbnailsPerVideo() const { return mThumbnailsPerVideo; }

		inline void setThumbnailWidth(int value) { mThumbnailWidth = value; mChanged = true; }
		inline void setThumbnailHeight(int value) { mThumbnailHeight = value; mChanged = true; }
		inline void setThumbnailCompression(int value) { mThumbnailCompression = value; mChanged = true; }
		inline void setThumbnailAspect(bool value) { mThumbnailAspect = value; mChanged = true; }
		inline void setThumbnailsPerVideo(int value) { mThumbnailsPerVideo = value; mChanged = true; }

		inline void setNewId(DataBase::Id newId) override { Q_UNUSED(newId) }
		inline void clear() override {}

	private:
		int  mThumbnailWidth;
		int  mThumbnailHeight;
		int  mThumbnailCompression;
		bool mThumbnailAspect;
		int	 mThumbnailsPerVideo;

		static const QString mTableDefinition;

		void prepareFields(QSqlQuery &query) const;
};
