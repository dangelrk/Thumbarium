// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "database.h"
#include "standbywin.h"

#include <QXmlStreamReader>

class CdCatImporter
{
	public:
		CdCatImporter(QWidget *parent, DataBase *db);
		~CdCatImporter();

		inline void setFile(const QString &filename)  { this->mFile = filename; }

		bool import();

	private:
		DataBase	*mDB;
		QString		 mFile;
		int			 mObjects;
		int			 mFiles;
		int			 mFolders;
		StandByWin	*sbwin;

		void   updateStatus();

		qint64 parseFileSize(const QString &size);
		bool   insertFile(QXmlStreamReader &xml, DataBase::Id folderId);
		bool   walkFile(QXmlStreamReader &xml, DataBase::Id folderId);
		bool   walkDirectory(QXmlStreamReader &xml, DataBase::Id parentId);
		bool   walkMedia(QXmlStreamReader &xml);
		bool   walkCatalog(QXmlStreamReader &xml);

};
