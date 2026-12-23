#pragma once

/* awffprobe.h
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

#include <QString>
#include <QJsonObject>
#include <QJsonArray>

namespace AwQtTools {
	class AwFFProbe
	{
		public:
			AwFFProbe() {}

			inline void setFFProbeExe(const QString &exe) { this->mFFProbeExe = exe; this->mIsAnalyzed = false; }
			inline void setFile(const QString &filename)  { this->mFile = filename; this->mIsAnalyzed = false; }

			bool	analyzeVideoFile();

			double	getFrameRate(int streamIndex) const;
			double	getAspectRatio(int streamIndex) const;
			double	getRunningTime(int streamIndex) const;
			qint32	getFrameCount(int streamIndex) const;
			QString	getCodecName(int streamIndex) const;
			int		getVideoStreamIndex(int lastindex = -1) const;
			int		getAudioStreamIndex(int lastindex = -1) const;
			int		getSubtitleStreamIndex(int lastindex = -1) const;

			qint32  getWidth(int streamIndex) const;
			qint32  getHeight(int streamIndex) const;

			inline int  getStreamCount() const { return mStreams.size(); }
			inline bool isAnalyzed()     const { return mIsAnalyzed; }

		protected:
			QString		mFile;

		private:
			QString		mFFProbeExe;
			QJsonObject	mData;
			QJsonArray	mStreams;
			QJsonObject	mFormat;
			bool		mIsAnalyzed;

			QJsonObject getStream(int streamIndex) const;
	};
}
