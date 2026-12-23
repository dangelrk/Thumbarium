/* awffprobe.cpp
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

#include "awffprobe.h"

#include <QVariant>
#include <QProcess>
#include <QStringList>
#include <QJsonDocument>
#include <QJsonDocument>

using namespace AwQtTools;

bool AwFFProbe::analyzeVideoFile()
{
	QStringList		args;
	QProcess		app;
	QByteArray		result;
	QJsonParseError error;
	QJsonDocument	json;

	mIsAnalyzed = false;

	args << "-v" << "quiet" << "-print_format" << "json" << "-show_format" << "-show_streams" << "-i" << mFile;

	app.setReadChannel(QProcess::StandardOutput);
	app.setProgram(mFFProbeExe);
	app.setArguments(args);
	app.start(QIODevice::ReadOnly);

	if(!app.waitForStarted()) return false;

	if(!app.waitForFinished(-1)) return false;

	if(app.exitStatus() != QProcess::NormalExit) return false;

	if(app.exitCode() != 0) return false;

	result = app.readAllStandardOutput();
	json   = QJsonDocument::fromJson(result, &error);

	if(error.error != QJsonParseError::NoError) return false;

	mData		= json.object();
	mStreams	= mData["streams"].toArray();
	mFormat		= mData["format"].toObject();
	mIsAnalyzed = true;

	return true;
}
QJsonObject AwFFProbe::getStream(int streamIndex) const
{
	QJsonArray::const_iterator it;

	for(it = mStreams.begin(); it != mStreams.end(); ++it) {
		if((*it).toObject()["index"].toInt() == streamIndex) {
			return (*it).toObject();
		}
	}

	return QJsonObject();
}
double AwFFProbe::getFrameRate(int streamIndex) const
{
	QJsonObject stream(getStream(streamIndex));

	if(!stream.isEmpty()) {
		QString v = stream["avg_frame_rate"].toVariant().toString();
		int p = v.indexOf("/");
		if(p != -1) {
			QString l = v.left(p);
			QString r = v.mid(p + 1);
			double li = l.toDouble();
			double ri = r.toDouble();
			if(ri != 0.0) {
				return li / ri;
			}
		} else {
			return v.toDouble();
		}
	}

	return 0.0;
}
double AwFFProbe::getAspectRatio(int streamIndex) const
{
	QJsonObject stream = getStream(streamIndex);

	if(!stream.isEmpty()) {
		QString v = stream["display_aspect_ratio"].toVariant().toString();
		int p = v.indexOf(":");
		if(p != -1) {
			QString l = v.left(p);
			QString r = v.mid(p + 1);
			double li = l.toDouble();
			double ri = r.toDouble();
			if(ri != 0.0) {
				return li / ri;
			}
		} else {
			return v.toDouble();
		}
	}

	return 0.0;
}
double AwFFProbe::getRunningTime(int streamIndex) const
{
	QJsonObject stream = getStream(streamIndex);

	if(!stream.isEmpty()) {
		if(!stream["duration"].isNull()) {
			return stream["duration"].toVariant().toDouble();
		} else if(!mFormat["duration"].isNull()) {
			return mFormat["duration"].toVariant().toDouble();
		}
	}

	return 0.0;
}
qint32 AwFFProbe::getFrameCount(int streamIndex) const
{
	QJsonObject stream = getStream(streamIndex);

	if(!stream.isEmpty()) {
		if(stream["nb_frames"].isNull()) {
			double dur = getRunningTime(streamIndex);
			if(dur > 0) {
				double fr = getFrameRate(streamIndex);
				return (qint32)(fr * dur);
			}
		} else {
			return stream["nb_frames"].toVariant().toInt();
		}
	}

	return 0;
}
QString AwFFProbe::getCodecName(int streamIndex) const
{
	QJsonObject stream = getStream(streamIndex);

	if(!stream.isEmpty()) {
		return stream["codec_name"].toVariant().toString();
	}

	return QString();
}
qint32 AwFFProbe::getWidth(int streamIndex) const
{
	QJsonObject stream = getStream(streamIndex);

	if(!stream.isEmpty()) {
		return stream["width"].toVariant().toInt();
	}

	return 0;
}
qint32 AwFFProbe::getHeight(int streamIndex) const
{
	QJsonObject stream = getStream(streamIndex);

	if(!stream.isEmpty()) {
		return stream["height"].toVariant().toInt();
	}

	return 0;
}
int AwFFProbe::getVideoStreamIndex(int lastindex) const
{
	QJsonArray::const_iterator it;

	for(it = mStreams.begin(); it != mStreams.end(); ++it) {
		if((*it).toObject()["codec_type"].toString().compare("video") == 0) {
			int idx = (*it).toObject()["index"].toVariant().toInt();
			if(idx > lastindex) return idx;
		}
	}

	return -1;
}
int AwFFProbe::getAudioStreamIndex(int lastindex) const
{
	QJsonArray::const_iterator it;

	for(it = mStreams.begin(); it != mStreams.end(); ++it) {
		if((*it).toObject()["codec_type"].toString().compare("audio") == 0) {
			int idx = (*it).toObject()["index"].toVariant().toInt();
			if(idx > lastindex) return idx;
		}
	}

	return -1;
}
int AwFFProbe::getSubtitleStreamIndex(int lastindex) const
{
	QJsonArray::const_iterator it;

	for(it = mStreams.begin(); it != mStreams.end(); ++it) {
		if((*it).toObject()["codec_type"].toString().compare("subtitle") == 0) {
			int idx = (*it).toObject()["index"].toVariant().toInt();
			if(idx > lastindex) return idx;
		}
	}

	return -1;
}
