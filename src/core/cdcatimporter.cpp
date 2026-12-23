// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "cdcatimporter.h"

#include <QDebug>
#include <QApplication>

#include <QXmlStreamReader>
#include <QFile>
#include <QLocale>
#include <QObject>

#include "database.h"
#include "folderrecord.h"
#include "entryrecord.h"
#include "filetype.h"

CdCatImporter::CdCatImporter(QWidget *parent, DataBase *db) : mDB(db)
{
	sbwin = new StandByWin(parent);

	sbwin->show();

	mObjects = 0;
	mFiles   = 0;
	mFolders = 0;

	updateStatus();
}
CdCatImporter::~CdCatImporter()
{
	delete sbwin;
}
void CdCatImporter::updateStatus()
{
	sbwin->setStatusText(QObject::tr("Importing Data\n\n%1 Objects\n%2 Folders\n%3 Files").arg(mObjects).arg(mFolders).arg(mFiles));
}
qint64 CdCatImporter::parseFileSize(const QString &size)
{
	int		posSpace;
	double	value;
	QString	unit;
	bool	ok;

	value    = 0;
	posSpace = size.indexOf(' ');
	if(posSpace != -1) {
		QLocale german(QLocale::German);
		value = german.toDouble(size.left(posSpace), &ok);
		if(!ok) {
			QLocale c(QLocale::C);
			value = c.toDouble(size.left(posSpace), &ok);
			if(!ok) {
				value = 0;
			}
		}
		unit = size.mid(posSpace + 1);
	} else {
		QLocale german(QLocale::German);
		value = german.toDouble(size, &ok);
		if(!ok) {
			QLocale c(QLocale::C);
			value = c.toDouble(size, &ok);
			if(!ok) {
				value = 0;
			}
		}
	}

	if(unit.compare("kb", Qt::CaseInsensitive) == 0) {
		value *= 1000;
	} else if(unit.compare("kib", Qt::CaseInsensitive) == 0) {
		value *= 1024;
	} else if(unit.compare("mb", Qt::CaseInsensitive) == 0) {
		value *= 1000000;
	} else if(unit.compare("mib", Qt::CaseInsensitive) == 0) {
		value *= 1024 * 1024;
	} else if(unit.compare("gb", Qt::CaseInsensitive) == 0) {
		value *= 1000000000;
	} else if(unit.compare("gib", Qt::CaseInsensitive) == 0) {
		value *= 1024 * 1024 * 1024;
	} else if(unit.compare("tb", Qt::CaseInsensitive) == 0) {
		value *= 1000000000000.0;
	} else if(unit.compare("tib", Qt::CaseInsensitive) == 0) {
		value *= 1024.0 * 1024.0 * 1024.0 * 1024.0;
	} else if(!unit.isEmpty() && !unit.startsWith("b", Qt::CaseInsensitive)) {
		value = 0;		// neither bytes nor a known unit
	}

	return (qint64)(value);
}
bool CdCatImporter::insertFile(QXmlStreamReader &xml, DataBase::Id folderId)
{
	EntryRecord			er(mDB);
	FileType::Generic	gt;
	FileType::Specific	st;
	QString				name = xml.attributes().value("name").toString();
	QString				fsize = xml.attributes().value("size").toString();
	qint64				filesize = parseFileSize(fsize);

	FileType::analyzeExtension(name, gt, st);

	er.setFileName(name);
	er.setFolder(folderId);
	er.setGenericType(gt);
	er.setSpecificType(st);
	er.setFileSize(filesize);

	if(!er.save()) {
		return false;
	}

	mFiles++;

	return true;
}
bool CdCatImporter::walkFile(QXmlStreamReader &xml, DataBase::Id folderId)
{
	bool res = true;

    if(!xml.isStartElement() || (xml.name().compare(QString("file"), Qt::CaseInsensitive) != 0)) return true;

	if(!insertFile(xml, folderId)) return false;

	while(res && xml.readNextStartElement()) {
        if(xml.name().compare(QString("file"), Qt::CaseInsensitive) == 0) {
			if(!insertFile(xml, folderId)) return false;
		} else {
			xml.skipCurrentElement();
		}
		QApplication::processEvents();
	}

	return res;
}
bool CdCatImporter::walkDirectory(QXmlStreamReader &xml, DataBase::Id parentId)
{
	bool res = true;
	DataBase::Id folderId;

    if(!xml.isStartElement() || (xml.name().compare(QString("directory"), Qt::CaseInsensitive) != 0)) return true;

	QString name = xml.attributes().value("name").toString();

	FolderRecord fr(mDB);

	fr.setName(xml.attributes().value("name").toString());
	fr.setParent(parentId);
	fr.setType(FolderRecord::FR_FOLDER);

	if(!fr.save()) {
		return false;
	}

	mFolders++;
	folderId = fr.getId();

	while(res && xml.readNextStartElement()) {
        if(xml.name().compare(QString("directory"), Qt::CaseInsensitive) == 0) {
			res = walkDirectory(xml, folderId);
        } else if(xml.name().compare(QString("file"), Qt::CaseInsensitive) == 0) {
			res = walkFile(xml, folderId);
		} else {
			xml.skipCurrentElement();
		}
		QApplication::processEvents();
	}

	return res;
}
bool CdCatImporter::walkMedia(QXmlStreamReader &xml)
{
	bool res = true;
	DataBase::Id folderId;

    if(!xml.isStartElement() || (xml.name().compare(QString("media"), Qt::CaseInsensitive) != 0)) return true;

	QString name = xml.attributes().value("name").toString();
	QString type = xml.attributes().value("type").toString();

	while(mDB->folderExists(name, FolderRecord::TopLevel)) {
		// TODO
		name = name + "X";
	}
	FolderRecord fr(mDB);

	if(type.compare("unknown", Qt::CaseInsensitive) == 0) {
		fr.setType(FolderRecord::FR_UNKNOWN);
	} else if(type.compare("cd", Qt::CaseInsensitive) == 0) {
		fr.setType(FolderRecord::FR_CD);
	} else if(type.compare("dvd", Qt::CaseInsensitive) == 0) {
		fr.setType(FolderRecord::FR_DVD);
	} else if(type.compare("HardDisc", Qt::CaseInsensitive) == 0) {
		fr.setType(FolderRecord::FR_HDD);
	} else if(type.compare("NetworkPlace", Qt::CaseInsensitive) == 0) {
		fr.setType(FolderRecord::FR_NETWORK);
	} else if(type.compare("flashdrive", Qt::CaseInsensitive) == 0) {
		fr.setType(FolderRecord::FR_FLASH);
	} else if(type.compare("other", Qt::CaseInsensitive) == 0) {
		fr.setType(FolderRecord::FR_OTHER);
	} else {
		fr.setType(FolderRecord::FR_UNKNOWN);
	}
	fr.setName(name);
	fr.setParent(FolderRecord::TopLevel);
	if(!fr.save()) {
		return false;
	}

	mObjects++;
	folderId = fr.getId();

	while(res && xml.readNextStartElement()) {
        if(xml.name().compare(QString("directory"), Qt::CaseInsensitive) == 0) {
			res = walkDirectory(xml, folderId);
		} else {
			xml.skipCurrentElement();
		}
		QApplication::processEvents();
	}

	return res;
}
bool CdCatImporter::walkCatalog(QXmlStreamReader &xml)
{
	bool res = true;

    if(!xml.isStartElement() || (xml.name().compare(QString("catalog"), Qt::CaseInsensitive) != 0)) return true;

	while(res && xml.readNextStartElement()) {
        if(xml.name().compare(QString("media"), Qt::CaseInsensitive) == 0) {
			res = res && walkMedia(xml);
		} else {
			xml.skipCurrentElement();
		}
		updateStatus();
		QApplication::processEvents();
	}

	return res;
}
bool CdCatImporter::import()
{
	QFile file(mFile);
	if(!file.open(QIODevice::ReadOnly)) return false;

	QXmlStreamReader xml;
	bool res = false;

	xml.setDevice(&file);

	if(!mDB->beginTransaction()) return false;

	if(xml.readNextStartElement()) {
        if(xml.name().compare(QString("catalog"), Qt::CaseInsensitive) == 0) {
			res = walkCatalog(xml);
        } else if(xml.name().compare(QString("media"), Qt::CaseInsensitive) == 0) {
			res = walkMedia(xml);
		}
	}

	if(xml.tokenType() == QXmlStreamReader::Invalid) xml.readNext();

	if(xml.hasError()) res = false;

	if(res) {
		res = mDB->commit();
	} else {
		mDB->rollback();
	}

	return res;
}
