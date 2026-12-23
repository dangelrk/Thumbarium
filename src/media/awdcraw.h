#pragma once

/* awdcraw.h
 * Version 0.1 [2015/11/26]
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
#include <QStringList>
#include <QByteArray>
#include <QImage>

namespace AwQtTools {
	class AwDcRaw
	{
		public:
			AwDcRaw() {}

			inline void setDcRawExe(const QString &exe) { this->mDcRawExe = exe; }

			QImage *getThumbnail(const QString &file);
			QImage *getPreview(const QString &file);

		private:
			QString	mDcRawExe;

			QByteArray  executeDcRaw(const QStringList &args);
			QImage     *getImage(const QStringList &args);
	};
}
