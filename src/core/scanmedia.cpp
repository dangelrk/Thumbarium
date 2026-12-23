// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "scanmedia.h"

#include "awdcraw.h"
#include "awffmpeg.h"
#include "settingsrecord.h"

#include <QDebug>

#include "appsettings.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QImage>
#include <QByteArray>
#include <QBuffer>

ScanMedia::ScanMedia(QObject *parent, DataBase *db) : ScanOperation(parent), mDB(db)
{
	mMediaRoot = new FolderRecord(mDB);

	AppSettings settings;

	#if defined(Q_OS_WIN32)
		settings.beginGroup("WINDOWS");
	#elif defined(Q_OS_LINUX)
		settings.beginGroup("LINUX");
	#endif

	mFfMpegExe    = settings.value("FFMPEG").toString();
	mFfProbeExe   = settings.value("FFPROBE").toString();
	mMediaInfoExe = settings.value("MEDIAINFO").toString();
	mDcRawExe     = settings.value("DCRAW").toString();

	settings.endGroup();
}

ScanMedia::~ScanMedia()
{
	qDeleteAll(mFolders.begin(), mFolders.end());
	mFolders.clear();
	if(mMediaRoot != nullptr) delete mMediaRoot;
}

bool ScanMedia::exec()
{
	bool res = false;

	mProgWin->setProgress1(0);
	mProgWin->setProgress2(0);
	mProgWin->setStatus1(tr("overall progress"));
	mProgWin->setTitle(tr("Scanning path"));
	mProgWin->show();

	mProgWin->setProgress2(5);
	mProgWin->setStatus1(tr("indexing folders"));
	res = buildFolderList();
	mProgWin->setProgress2(100);
	mProgWin->setProgress1(10);
	if(!res) {
		mProgWin->hide();
		return false;
	}

	mProgWin->setProgress2(0);
	mProgWin->setStatus1(tr("indexing files"));
	res = buildFileList();
	mProgWin->setProgress2(100);
	mProgWin->setProgress1(20);
	if(!res) {
		mProgWin->hide();
		return false;
	}

	if(!mDB->beginTransaction()) {
		mProgWin->hide();
		return false;
	}

	mProgWin->setProgress2(0);
	mProgWin->setStatus1(tr("building folder records"));
	res = buildFolderRecords();
	mProgWin->setProgress2(100);
	mProgWin->setProgress1(30);
	if(!res) {
		qDebug() << "rollback";
		mDB->rollback();
		mProgWin->hide();
		return false;
	}

	mProgWin->setProgress2(0);
	mProgWin->setStatus1(tr("building file records"));
	res = buildFileRecords();
	mProgWin->setProgress2(100);
	mProgWin->setProgress1(60);
	if(!res) {
		qDebug() << "rollback";
		mDB->rollback();
		mProgWin->hide();
		return false;
	}

	mProgWin->setProgress2(0);
	mProgWin->setStatus1(tr("inserting data"));
	res = insertFileData();
	mProgWin->setProgress2(100);
	mProgWin->setProgress1(100);
	if(!res) {
		qDebug() << "rollback";
		mDB->rollback();
		mProgWin->hide();
		return false;
	}





	qDebug() << "committed";
	mDB->commit();

	mProgWin->hide();

	return true;
}

bool ScanMedia::buildFolderList()
{
	QDir			 dir(mBasePath);
	QString			 path = dir.canonicalPath();
	QDirIterator	 dit(path, QDirIterator::Subdirectories);
	FolderEntry		*fe;

	mFolders.clear();
	fe = new FolderEntry();
	fe->mFullPath     = mBasePath;
	fe->mRelativePath = "";
	mFolders.append(fe);

	while(dit.hasNext()) {
		dit.next();

		if((dit.fileName().compare(".") != 0) && (dit.fileName().compare("..") != 0)) {
			if(dit.fileInfo().isDir()) {
				fe = new FolderEntry();

				fe->mFullPath     = dit.filePath();
				fe->mRelativePath = fe->mFullPath.mid(path.length() + 1);
				mFolders.append(fe);

				mProgWin->setStatus2(fe->mRelativePath);
			}
		}
		QCoreApplication::processEvents();
		if(isCancelRequested()) return false;
	}

	if(mFolders.size() > 0) return true;

	return false;
}

bool ScanMedia::buildFolderRecords()
{
	int			 pos, max;
	bool		 res;
	FolderEntry	*folder;

	mMediaRoot->setName(mMediaName);
	mMediaRoot->setType(mType);
	mMediaRoot->setParent(FolderRecord::TopLevel);

	res = mMediaRoot->save();
	if(!res) return false;

	pos = 0;
	max = mFolders.size();

	QList<FolderEntry *>::iterator it;
	for(it = mFolders.begin(); it != mFolders.end(); ++it) {
		folder = *it;
		DataBase::Id id = mDB->resolveFolderPath(mMediaName, folder->mRelativePath, (int)mType, true);
		if(id != FolderRecord::TopLevel) {
			folder->mId = id;
		}

		mProgWin->setProgress2((int)(pos * 100 / max));
		QCoreApplication::processEvents();
		if(isCancelRequested()) return false;
		pos++;
	}

	return true;
}

bool ScanMedia::buildFileList()
{
	FileEntry	*fe;
	FolderEntry	*folder;
	int			 pos, max;

	pos = 0;
	max = mFolders.size();

	QList<FolderEntry *>::iterator it;
	for(it = mFolders.begin(); it != mFolders.end(); ++it) {
		folder = *it;
		QDir			 dir(folder->mFullPath);
		QString			 path = dir.canonicalPath();
		QDirIterator	 dit(path);

		folder->mFiles.clear();
		while(dit.hasNext()) {
			dit.next();

			if(dit.fileInfo().isFile()) {
				fe = new FileEntry();

				fe->mFileName = dit.fileName();
				fe->mFullName = dit.filePath();
				fe->mFileSize = dit.fileInfo().size();

				identifyFileType(fe->mFullName, fe->mGenericType, fe->mSpecificType);

				folder->mFiles.append(fe);
				mProgWin->setStatus2(fe->mFileName);
			}
		}

		mProgWin->setProgress2((int)(pos * 100 / max));
		QCoreApplication::processEvents();
		if(isCancelRequested()) return false;
		pos++;
	}

	return true;
}

bool ScanMedia::buildFileRecords()
{
	int			 poso, maxo, posi, maxi;
	FolderEntry	*folder;
	FileEntry	*file;

	poso = 0;
	maxo = mFolders.size();

qDebug() << "------------------------------";

	QList<FolderEntry *>::iterator ito;
	for(ito = mFolders.begin(); ito != mFolders.end(); ++ito) {
		folder = *ito;
		posi   = 0;
		maxi   = folder->mFiles.size();

		QList<FileEntry *>::iterator iti;
		for(iti = folder->mFiles.begin(); iti != folder->mFiles.end(); ++iti) {
			file = *iti;
			mProgWin->setStatus2(file->mFileName);
			QCoreApplication::processEvents();

qDebug() << "analyzing file " << folder->mFullPath << file->mFileName;

			file->mRecord = new EntryRecord(mDB);
			file->mRecord->setFileName(file->mFileName);
			file->mRecord->setFileSize(file->mFileSize);
			file->mRecord->setFolder(folder->mId);
			file->mRecord->setGenericType(file->mGenericType);
			file->mRecord->setSpecificType(file->mSpecificType);

			switch(file->mGenericType) {
				case FileType::GT_AUDIO:
					break;
				case FileType::GT_IMAGE:
				case FileType::GT_RAWIMAGE:
					if(!buildThumbnails(file->mFullName, file->mGenericType, file->mSpecificType, file->mThumbs)) {
qDebug() << "buildThumnails() failed for " << file->mFullName;
						return false;
					}
/*
					if(!buildImageDetail(file->mFullName, file->mVideoDetail)) {
qDebug() << "buildVideoDetail() failed for " << file->mFullName;
						return false;
					}
*/
					break;
				case FileType::GT_UNKNOWN:
					break;
				case FileType::GT_VIDEO:
					if(!buildThumbnails(file->mFullName, file->mGenericType, file->mSpecificType, file->mThumbs)) {
qDebug() << "buildThumnails() failed for " << file->mFullName;
						return false;
					}
					if(!buildVideoDetail(file->mFullName, file->mVideoDetail)) {
qDebug() << "buildVideoDetail() failed for " << file->mFullName;
						return false;
					}
					break;
			}

			mProgWin->setProgress2((int)(posi * 100 / maxi));
			QCoreApplication::processEvents();
			if(isCancelRequested()) return false;
			posi++;
		}

		mProgWin->setProgress1((int)(poso * 30 / maxo) + 30);
		QCoreApplication::processEvents();
		if(isCancelRequested()) return false;
		poso++;
	}

	return true;
}

bool ScanMedia::insertFileData()
{
	int			 poso, maxo, posi, maxi;
	FolderEntry	*folder;
	FileEntry	*file;

	poso = 0;
	maxo = mFolders.size();

	mProgWin->setStatus2("");
	QCoreApplication::processEvents();

	QList<FolderEntry *>::iterator ito;
	for(ito = mFolders.begin(); ito != mFolders.end(); ++ito) {
		folder = *ito;
		posi   = 0;
		maxi   = folder->mFiles.size();

		QList<FileEntry *>::iterator iti;
		for(iti = folder->mFiles.begin(); iti != folder->mFiles.end(); ++iti) {
			file = *iti;

			if(!file->mRecord->save()) {
				return false;
			}

			DataBase::Id id = file->mRecord->getId();

			for(QList<VideoDetailRecord *>::iterator it = file->mVideoDetail.begin(); it != file->mVideoDetail.end(); ++it) {
				VideoDetailRecord *vdr = (*it);

				vdr->setEntry(id);
				if(!vdr->save()) {
					return false;
				}
			}

			for(QList<ThumbnailRecord *>::iterator it = file->mThumbs.begin(); it != file->mThumbs.end(); ++it) {
				ThumbnailRecord *tr = (*it);

				tr->setEntry(id);
				if(!tr->save()) {
					return false;
				}
			}

			mProgWin->setProgress2((int)(posi * 100 / maxi));
			QCoreApplication::processEvents();
			if(isCancelRequested()) return false;
			posi++;
		}

		mProgWin->setProgress1((int)(poso * 40 / maxo) + 60);
		QCoreApplication::processEvents();
		if(isCancelRequested()) return false;
		poso++;
	}

	return true;
}

void ScanMedia::identifyFileType(const QString &filename, FileType::Generic &type, FileType::Specific &stype)
{
	FileType::analyzeExtension(filename, type, stype);
}

bool ScanMedia::buildVideoDetail(const QString &filename, QList<VideoDetailRecord *> &details)
{
	VideoDetailRecord *vdr;

	AwQtTools::AwFFProbe ffp;

	ffp.setFFProbeExe(mFfProbeExe);
	ffp.setFile(filename);

	if(!ffp.analyzeVideoFile()) return false;

	int vid = ffp.getVideoStreamIndex();

	vdr = new VideoDetailRecord(mDB);
	vdr->setHeight(ffp.getHeight(vid));
	vdr->setWidth(ffp.getWidth(vid));
	vdr->setRuntime((int)ffp.getRunningTime(vid));
	vdr->setCodec(ffp.getCodecName(vid));
	details.append(vdr);

	return true;
}

bool ScanMedia::buildThumbsFFMpeg(const QString &filename, QList<ThumbnailRecord *> &thumbs, FileType::Generic &type)
{
	AwQtTools::AwFFMpeg	 ffm;
	QDir tempPath(QDir::tempPath());
	int	imgcount = 0;

	if(!tempPath.mkpath("thumbarium")) {
		return false;
	}

	if(!tempPath.cd("thumbarium")) {
		return false;
	}

	ffm.setFFMpegExe(mFfMpegExe);
	ffm.setFFProbeExe(mFfProbeExe);
	ffm.setFile(filename);
	if(!ffm.analyzeVideoFile()) {
		return false;
	}

	int nw, nh;

	if(mDB->getSettings()->getThumbnailAspect()) {
		double aspect;
		int iw, ih, vsi;

		vsi    = ffm.getVideoStreamIndex();
		aspect = ffm.getAspectRatio(vsi);
		iw     = ffm.getWidth(vsi);
		ih     = ffm.getHeight(vsi);

		nw = (iw > ih) ? mDB->getSettings()->getThumbnailWidth() : ((int)(mDB->getSettings()->getThumbnailHeight() * aspect / 2)) * 2;
		nh = (iw > ih) ? ((int)(mDB->getSettings()->getThumbnailWidth() / aspect / 2)) * 2 : mDB->getSettings()->getThumbnailHeight();
	} else {
		nw = mDB->getSettings()->getThumbnailWidth();
		nh = mDB->getSettings()->getThumbnailHeight();
	}

	if(type == FileType::GT_VIDEO) {
		imgcount = mDB->getSettings()->getThumbnailsPerVideo();

		if(!ffm.generateThumbnailsFast(imgcount, nw, nh, tempPath, "thumb", AwQtTools::AwFFMpeg::IT_PNG)) {
			return false;
		}
	} else if(type == FileType::GT_IMAGE) {
		QString targetfile = QDir::toNativeSeparators(tempPath.filePath("thumb001.png"));

		imgcount = 1;

		if(!ffm.generateThumbnailFromImage(nw, nh, targetfile)) {
			return false;
		}
	}

	for(int i = 1; i <= imgcount; i++) {
		QImage  img;
		QString imgname = QDir::toNativeSeparators(tempPath.filePath(QString("thumb%1.png").arg(i, 3, 10, QChar('0'))));

		img.load(imgname, "PNG");

		QByteArray	ba;
		QBuffer		buffer(&ba);

		if(!img.save(&buffer, "JPG", mDB->getSettings()->getThumbnailCompression())) {
			return false;
		}

		ThumbnailRecord *tr = new ThumbnailRecord(mDB);
		tr->setImageData(ba);
		thumbs.append(tr);

		QFile::remove(imgname);
	}

	return true;
}

bool ScanMedia::buildThumbnails(const QString &filename, FileType::Generic type, FileType::Specific stype, QList<ThumbnailRecord *> &thumbs)
{
	if(type == FileType::GT_VIDEO) {
		return buildThumbsFFMpeg(filename, thumbs, type);
	} else if((type == FileType::GT_IMAGE) || (type == FileType::GT_RAWIMAGE)) {
		QImage img;

		if(type == FileType::GT_IMAGE) {
			QImage image;

			switch(stype) {
				case FileType::ST_JPEG:	image.load(filename, "JPG");	break;
				case FileType::ST_PNG:	image.load(filename, "PNG");	break;
				case FileType::ST_BMP:	image.load(filename, "BMP");	break;
				case FileType::ST_GIF:	image.load(filename, "GIF");	break;
				case FileType::ST_PBM:	image.load(filename, "PBM");	break;
				case FileType::ST_PGM:	image.load(filename, "PGM");	break;
				case FileType::ST_PPM:	image.load(filename, "PPM");	break;
				case FileType::ST_XBM:	image.load(filename, "XBM");	break;
				case FileType::ST_XPM:	image.load(filename, "XPM");	break;
				default:
					// use ffmpeg
					return buildThumbsFFMpeg(filename, thumbs, type);
			}

			img = image.scaled(mDB->getSettings()->getThumbnailWidth(),
							   mDB->getSettings()->getThumbnailHeight(),
							   mDB->getSettings()->getThumbnailAspect() ? Qt::KeepAspectRatio : Qt::IgnoreAspectRatio,
							   Qt::FastTransformation);
		} else if(type == FileType::GT_RAWIMAGE) {
			AwQtTools::AwDcRaw  dcr;
			QImage			   *image;

			dcr.setDcRawExe(mDcRawExe);
			image = dcr.getThumbnail(filename);

			if(image == nullptr) {
				image = dcr.getPreview(filename);
			}

			if(image == nullptr) {
				return false;
			}

			img = image->scaled(mDB->getSettings()->getThumbnailWidth(),
								mDB->getSettings()->getThumbnailHeight(),
								mDB->getSettings()->getThumbnailAspect() ? Qt::KeepAspectRatio : Qt::IgnoreAspectRatio,
								Qt::FastTransformation);
//			delete image;	// crashes, WHY?
		}

		QByteArray	ba;
		QBuffer		buffer(&ba);

		if(!img.save(&buffer, "JPG", mDB->getSettings()->getThumbnailCompression())) {
			return false;
		}

		ThumbnailRecord *tr = new ThumbnailRecord(mDB);
		tr->setImageData(ba);
		thumbs.append(tr);
	}

	return true;
}
