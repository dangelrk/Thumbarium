/* awdcraw.cpp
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

#include "awdcraw.h"

#include <QProcess>

#include <QDebug>

using namespace AwQtTools;

QByteArray AwDcRaw::executeDcRaw(const QStringList &args)
{
	QProcess	app;
	QByteArray	result;

	app.setReadChannel(QProcess::StandardOutput);
	app.setProgram(mDcRawExe);
	app.setArguments(args);
	app.start(QIODevice::ReadOnly);

	if(!app.waitForStarted()) return QByteArray();

	if(!app.waitForFinished(-1)) return QByteArray();

	if(app.exitStatus() != QProcess::NormalExit) return QByteArray();

	if(app.exitCode() != 0) return QByteArray();

	result = app.readAllStandardOutput();

	return result;
}

QImage *AwDcRaw::getImage(const QStringList &args)
{
	QByteArray data = executeDcRaw(args);
	if(data.size() == 0) return nullptr;

	QImage *image = new QImage();
	if(image == nullptr) return nullptr;

	if(image->loadFromData(data)) {
		return image;
	} else {
		delete image;
	}

	return nullptr;
}

QImage *AwDcRaw::getThumbnail(const QString &file)
{
	QStringList args;

	args << "-e" << "-c" << file;

	return getImage(args);
}

QImage *AwDcRaw::getPreview(const QString &file)
{
	QStringList args;

	args << "-T" << "-h" << "-j" << "-o" << "1" << "-c" << file;

	return getImage(args);
}
