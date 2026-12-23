// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "job.h"

#include <QFile>
#include "database.h"

#include <QXmlStreamReader>

// Takes over the media of a CdCat catalog (XML export), names and sizes only
class CdCatImporter final : public Job
{
	Q_OBJECT

	public:
		CdCatImporter(const QString &catalog, const QString &xmlFile, QObject *parent = nullptr);
		~CdCatImporter() override { stop(); }

		QString title() const override;

	protected:
		Result work() override;

	private:
		QString		 mCatalog;
		QString		 mFile;
		QFile		 mSource;
		DataBase	*mDB	  = nullptr;
		int			 mObjects = 0;
		int			 mFiles	  = 0;
		int			 mFolders = 0;
		int			 mDepth	  = 0;
		JobProgress	 mState;

		void   updateStatus(const QString &item);

		qint64 parseFileSize(const QString &size);
		bool   insertFile(QXmlStreamReader &xml, DataBase::Id folderId);
		bool   walkFile(QXmlStreamReader &xml, DataBase::Id folderId);
		bool   walkDirectory(QXmlStreamReader &xml, DataBase::Id parentId);
		bool   walkMedia(QXmlStreamReader &xml);
		bool   walkCatalog(QXmlStreamReader &xml);

};
