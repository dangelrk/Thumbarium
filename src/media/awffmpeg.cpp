/* awffmpeg.cpp
 * Version 0.1 [2015/11/25]
 * Copyright (C) 2015 Ronny Krüger
 *
 * This file is part of AWQT-Tools.
 *
 * AWQT-Tools is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * AWPB-Tools is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with AWPB-Tools.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "awffmpeg.h"

#include <QProcess>
#include <QDebug>

using namespace AwQtTools;

bool AwFFMpeg::executeFFMpeg(const QStringList &args)
{
	QProcess	app;

	app.setReadChannel(QProcess::StandardOutput);
	app.setProgram(mFFMpegExe);
	app.setArguments(args);
	app.start(QIODevice::ReadOnly);

	if(!app.waitForStarted()) return false;

	if(!app.waitForFinished(-1)) return false;

	if(app.exitStatus() != QProcess::NormalExit) return false;

	if(app.exitCode() != 0) return false;

	return true;
}
bool AwFFMpeg::generateThumbnailsTiledFill(int tilewidth, int tileheight, int tilex, int tiley, int tilecount, const QDir &folder, const QString &basename, ImageType imagetype)
{
	return generateThumbnailsTiled(tilex * tiley * tilecount, tilewidth, tileheight, tilex, tiley, folder, basename, imagetype);
}
bool AwFFMpeg::generateThumbnails(int imgcount, int imgwidth, int imgheight, const QDir &folder, const QString &basename, ImageType imagetype)
{
	return generateThumbnailsTiled(imgcount, imgwidth, imgheight, 1, 1, folder, basename, imagetype);
}
bool AwFFMpeg::generateThumbnailsTiled(int imgcount, int imgwidth, int imgheight, int tilex, int tiley, const QDir &folder, const QString &basename, ImageType imagetype)
{
	QString	ext;
	int		videoStream;
	double  frameCount;

	switch(imagetype) {
		case IT_JPG:
			ext = "jpg";
			break;
		case IT_PNG:
			ext = "png";
			break;
		default:
			return false;
	}
	if(!isAnalyzed()) {
		if(!analyzeVideoFile()) return false;
	}

	videoStream = getVideoStreamIndex();
	if(videoStream < 0) return false;

	frameCount = getFrameCount(videoStream);
	if(frameCount > 0) {
		QDir		targetPath(folder);
		QString		target;
		QStringList	args;
		QString		filter;

		target = QDir::toNativeSeparators(targetPath.filePath(basename + "." + ext));
		filter = QString("select='not(mod(n,floor(%1/%2)))',scale=%3:%4,tile=%5x%6").arg(frameCount).arg(imgcount - 1).arg(imgwidth).arg(imgheight).arg(tilex).arg(tiley);

		args << "-i" << mFile << "-y" << "-frames" << "-1" << "-q:v" << "1" << "-vsync" << "0" << "-vf" << filter << target;

		if(executeFFMpeg(args)) return true;
	}

	return false;
}
bool AwFFMpeg::generateThumbnailsFast(int imgcount, const QDir &folder, const QString &basename, ImageType imagetype)
{
	return generateThumbnailsFast(imgcount, -1, -1, folder, basename, imagetype);
}
bool AwFFMpeg::generateThumbnailsFast(int imgcount, int imgwidth, int imgheight, const QDir &folder, const QString &basename, ImageType imagetype)
{
	QString	ext;
	int		videoStream;
	double  duration;

	switch(imagetype) {
		case IT_JPG:
			ext = "jpg";
			break;
		case IT_PNG:
			ext = "png";
			break;
		default:
			return false;
	}
	if(!isAnalyzed()) {
		if(!analyzeVideoFile()) return false;
	}

	videoStream = getVideoStreamIndex();
	if(videoStream < 0) return false;

	duration = getRunningTime(videoStream);
	if(duration > 0) {
		QDir		targetPath(folder);
		QString		target;
		QStringList	args;
		QString		timeindex;
		int			secondStep, pos;

		secondStep = duration / (imgcount + 2);		// add 2 to skip first and last videoframe
		pos		   = secondStep;

		for(int i = 1; i <= imgcount; i++) {
			int hour, minute, second;

			minute  = pos / 60;
			second  = pos % 60;
			hour    = minute / 60;
			minute  = minute % 60;
			pos    += secondStep;

			timeindex = QString("%1:%2:%3").arg(hour, 2, 10, QChar('0')).arg(minute, 2, 10, QChar('0')).arg(second, 2, 10, QChar('0'));
			target = QDir::toNativeSeparators(targetPath.filePath(basename + QString("%1").arg(i, 3, 10, QChar('0')) + "." + ext));

			args.clear();
			args << "-y" << "-ss" << timeindex << "-i" << mFile << "-vframes" << "1";
			if((imgwidth!= -1) && (imgheight != -1)) {
				args << "-vf" << QString("scale=%1:%2").arg(imgwidth).arg(imgheight);
			}
			args << target;

			if(!executeFFMpeg(args)) return false;
		}
		return true;
	}

	return false;
}

bool AwFFMpeg::generateThumbnailFromImage(int imgwidth, int imgheight, const QString &targetimage)
{
	int	videoStream;

	if(!isAnalyzed()) {
		if(!analyzeVideoFile()) return false;
	}

	videoStream = getVideoStreamIndex();
	if(videoStream < 0) return false;

	QStringList	args;

	args << "-y" << "-i" << mFile;
	if((imgwidth!= -1) && (imgheight != -1)) {
		args << "-vf" << QString("scale=%1:%2").arg(imgwidth).arg(imgheight);
	}
	args << targetimage;

	if(!executeFFMpeg(args)) return false;

	return true;
}
