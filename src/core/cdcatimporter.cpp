// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "cdcatimporter.h"

#include <QXmlStreamReader>
#include <QFile>
#include <QLocale>
#include <QFileInfo>

#include "catalogsettings.h"
#include "database.h"
#include "folderrecord.h"
#include "entryrecord.h"
#include "filetype.h"

CdCatImporter::CdCatImporter(const QString &catalog, const QString &xmlFile, QObject *parent)
	: Job(parent), mCatalog(catalog), mFile(xmlFile)
{
}

QString CdCatImporter::title() const
{
	return tr("Importing CdCat catalog");
}

void CdCatImporter::updateStatus(const QString &item)
{
	mState.item	 = item;
	mState.count = mFiles;
	if(mSource.size() > 0) mState.fraction = static_cast<double>(mSource.pos()) / mSource.size();
	report(mState);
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
	QString				name = xml.attributes().value("name").toString();
	QString				fsize = xml.attributes().value("size").toString();
	qint64				filesize = parseFileSize(fsize);

	if(!mDB->getSettings()->selection().contains(name)) return true;

	// nameless or listed twice: skip it, the rest is still worth having
	QSqlQuery query = mDB->newQuery();
	query.prepare("SELECT 1 FROM Entry WHERE folder = ? AND filename = ?");
	query.addBindValue(folderId);
	query.addBindValue(name);
	if(!query.exec()) return false;
	if(name.isEmpty() || query.next()) return true;

	er.setFileName(name);
	er.setFolder(folderId);
	er.setGenericType(FileType::fromFileName(name));
	er.setFileSize(filesize);

	if(!er.save()) {
		return false;
	}

	mFiles++;
	updateStatus(name);

	return true;
}
bool CdCatImporter::walkFile(QXmlStreamReader &xml, DataBase::Id folderId)
{
	bool res = true;

    if(!xml.isStartElement() || (xml.name().compare(QString("file"), Qt::CaseInsensitive) != 0)) return true;

	if(!insertFile(xml, folderId)) return false;

	while(res && !isCancelled() && xml.readNextStartElement()) {
        if(xml.name().compare(QString("file"), Qt::CaseInsensitive) == 0) {
			if(!insertFile(xml, folderId)) return false;
		} else {
			xml.skipCurrentElement();
		}
	}

	return res;
}
bool CdCatImporter::walkDirectory(QXmlStreamReader &xml, DataBase::Id parentId)
{
	bool res = true;
	DataBase::Id folderId;

    if(!xml.isStartElement() || (xml.name().compare(QString("directory"), Qt::CaseInsensitive) != 0)) return true;

	FolderRecord fr(mDB);

	const QString name = xml.attributes().value("name").toString();
	QSqlQuery	  query = mDB->newQuery();

	// listed twice: put both together
	FolderRecord::prepareFullSelectQueryByNameAndParent(query, name, parentId);
	if(!query.exec()) return false;
	if(query.next()) {
		folderId = query.value(0).toLongLong();
	} else {
		fr.setName(name);
		fr.setParent(parentId);
		fr.setType(FolderRecord::FR_FOLDER);
		if(!fr.save()) return false;
		mFolders++;
		folderId = fr.getId();
	}

	// no real disk is that deep, but a broken file could exhaust the stack
	if(mDepth >= 500) {
		xml.raiseError(tr("Too many nested folders"));
		return false;
	}
	mDepth++;

	while(res && !isCancelled() && xml.readNextStartElement()) {
        if(xml.name().compare(QString("directory"), Qt::CaseInsensitive) == 0) {
			res = walkDirectory(xml, folderId);
        } else if(xml.name().compare(QString("file"), Qt::CaseInsensitive) == 0) {
			res = walkFile(xml, folderId);
		} else {
			xml.skipCurrentElement();
		}
	}
	mDepth--;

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

	while(res && !isCancelled() && xml.readNextStartElement()) {
        if(xml.name().compare(QString("directory"), Qt::CaseInsensitive) == 0) {
			res = walkDirectory(xml, folderId);
		} else {
			xml.skipCurrentElement();
		}
	}
	for(int removed = 1; res && !isCancelled() && (removed > 0);) res = FolderRecord::removeEmpty(mDB, folderId, 5000, removed);

	return res;
}
bool CdCatImporter::walkCatalog(QXmlStreamReader &xml)
{
	bool res = true;

    if(!xml.isStartElement() || (xml.name().compare(QString("catalog"), Qt::CaseInsensitive) != 0)) return true;

	while(res && !isCancelled() && xml.readNextStartElement()) {
        if(xml.name().compare(QString("media"), Qt::CaseInsensitive) == 0) {
			res = res && walkMedia(xml);
		} else {
			xml.skipCurrentElement();
		}
	}

	return res;
}
Job::Result CdCatImporter::work()
{
	DataBase db;

	db.setFile(mCatalog);
	if(!db.init() || !db.open()) return fail(db.errorText());
	mDB = &db;
	if(db.getSettings()->selection().isEmpty()) return fail(tr("No file types are chosen. Please choose them in the settings of the catalog."));

	mSource.setFileName(mFile);
	if(!mSource.open(QIODevice::ReadOnly)) return fail(mSource.errorString());
	if(!db.beginTransaction()) return fail(tr("The catalog cannot be written."));

	mState.step = tr("Reading %1").arg(QFileInfo(mFile).fileName());

	QXmlStreamReader xml(&mSource);
	bool			 res = false;

	if(xml.readNextStartElement()) {
		if(xml.name().compare(QString("catalog"), Qt::CaseInsensitive) == 0) {
			res = walkCatalog(xml);
		} else if(xml.name().compare(QString("media"), Qt::CaseInsensitive) == 0) {
			res = walkMedia(xml);
		}
	}

	// all or nothing
	if(isCancelled()) {
		db.rollback();
		return Cancelled;
	}
	if(xml.hasError() || !res) {
		db.rollback();
		return fail(xml.hasError() ? tr("Line %1: %2").arg(xml.lineNumber()).arg(xml.errorString()) : tr("This is not a CdCat catalog, or the catalog cannot be written."));
	}

	return db.commit() ? Succeeded : fail(tr("The catalog cannot be written."));
}
