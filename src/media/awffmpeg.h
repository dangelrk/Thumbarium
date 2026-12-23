#pragma once

/* awffmpeg.h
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

#include <QDir>

namespace AwQtTools {
	class AwFFMpeg : public AwFFProbe
	{
		public:
			enum ImageType {
				IT_PNG,
				IT_JPG
			};

			AwFFMpeg() {}

			inline void setFFMpegExe(const QString &exe) { this->mFFMpegExe = exe; }

			bool generateThumbnailsTiledFill(int tilewidth, int tileheight, int tilex, int tiley, int tilecount, const QDir &folder, const QString &basename, ImageType imagetype);
			bool generateThumbnails(int imgcount, int imgwidth, int imgheight, const QDir &folder, const QString &basename, ImageType imagetype);
			bool generateThumbnailsTiled(int imgcount, int imgwidth, int imgheight, int tilex, int tiley, const QDir &folder, const QString &basename, ImageType imagetype);
			bool generateThumbnailsFast(int imgcount, const QDir &folder, const QString &basename, ImageType imagetype);
			bool generateThumbnailsFast(int imgcount, int imgwidth, int imgheight, const QDir &folder, const QString &basename, ImageType imagetype);
			bool generateThumbnailFromImage(int imgwidth, int imgheight, const QString &targetimage);

		private:
			QString	mFFMpegExe;

			bool executeFFMpeg(const QStringList &args);
	};
}
