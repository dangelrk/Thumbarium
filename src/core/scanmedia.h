// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "database.h"
#include "folderrecord.h"
#include "entryrecord.h"
#include "thumbnailrecord.h"
#include "videodetailrecord.h"
#include "scanoperation.h"

#include <QList>
#include <QStringList>

class ScanMedia : public ScanOperation
{
	private:
		class FileEntry {
			public:
				FileEntry() {
					mRecord = nullptr;
				}
				~FileEntry() {
					if(mRecord != nullptr) delete mRecord;
					qDeleteAll(mThumbs.begin(), mThumbs.end());
					mThumbs.clear();
					qDeleteAll(mVideoDetail.begin(), mVideoDetail.end());
					mVideoDetail.clear();
				}

				QString						 mFileName;
				QString						 mFullName;
				qint64						 mFileSize;
				FileType::Generic			 mGenericType;
				FileType::Specific			 mSpecificType;
				EntryRecord					*mRecord;
				QList<VideoDetailRecord *>	mVideoDetail;
				QList<ThumbnailRecord *>	 mThumbs;
				bool						 mRemove;
		};

		class FolderEntry {
			public:
				FolderEntry() {}
				~FolderEntry() {
					qDeleteAll(mFiles.begin(), mFiles.end());
					mFiles.clear();
				}

				QString				 mFullPath;
				QString				 mRelativePath;
				DataBase::Id		 mId;
				QList<FileEntry *>	 mFiles;
				bool				 mRemove;
		};

	public:
		ScanMedia(QObject *parent, DataBase *db);
		~ScanMedia();

		inline void setBasePath(const QString &path) { mBasePath = path; }
		inline void setMediaName(const QString &name) { mMediaName = name; }
		inline void setType(FolderRecord::Type type) { mType = type; }

		bool exec();

		// files that are in the catalog but could not be decoded
		inline const QStringList &failedFiles() const { return mFailedFiles; }

	private:
		DataBase			   *mDB;
		QString					mBasePath;
		QString					mMediaName;
		FolderRecord::Type		mType;
		FolderRecord		   *mMediaRoot;
		QList<FolderEntry *>	mFolders;
		QString					mFfMpegExe;
		QString					mFfProbeExe;
		QString					mMediaInfoExe;
		QString					mDcRawExe;
		QStringList				mFailedFiles;

		bool buildFolderList();
		bool buildFolderRecords();
		bool buildFileList();
		bool buildFileRecords();
		bool insertFileData();

		bool buildThumbsFFMpeg(const QString &filename, QList<ThumbnailRecord *> &thumbs, FileType::Generic &type);

		void identifyFileType(const QString &filename, FileType::Generic &type, FileType::Specific &stype);
		bool buildVideoDetail(const QString &filename, QList<VideoDetailRecord *> &details);
		bool buildThumbnails(const QString &filename, FileType::Generic type, FileType::Specific stype, QList<ThumbnailRecord *> &thumbs);
};
