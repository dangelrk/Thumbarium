// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "database.h"

#include <QDebug>

#include <QUuid>
#include <QFile>
#include <QSqlQuery>
#include <QDir>
#include <QStringList>

#include "entryrecord.h"
#include "videodetailrecord.h"
#include "audiodetailrecord.h"
#include "subtitledetailrecord.h"
#include "imagedetailrecord.h"
#include "folderrecord.h"
#include "thumbnailrecord.h"
#include "settingsrecord.h"

DataBase::DataBase()
{
	mActiveTransaction = false;
	mSettings          = new SettingsRecord(this);
}

DataBase::~DataBase()
{
	close();
	delete mSettings;

	if(!mConnName.isEmpty()) {
		mHandle = QSqlDatabase();		// drop the last reference first
		QSqlDatabase::removeDatabase(mConnName);
	}
}

// every catalog has its own settings; never carry them over from the last one
void DataBase::resetSettings()
{
	delete mSettings;
	mSettings = new SettingsRecord(this);
}

bool DataBase::init()
{
	QUuid uuid = QUuid::createUuid();

	mConnName = uuid.toString();
	mHandle = QSqlDatabase::addDatabase("QSQLITE", mConnName);

	return isValid();
}

bool DataBase::open()
{
	if(!isValid())				  return false;
	if(mFileName.isEmpty())		  return false;
	if(!QFile::exists(mFileName)) return false;

	mHandle.setDatabaseName(mFileName);
	mHandle.open();

	if(!isOpen()) return false;

	QSqlQuery query(mHandle);
	if(!query.exec("PRAGMA foreign_keys = ON")) {
		close();
		return false;
	}

	resetSettings();
	if(!mSettings->load(1)) {
		close();
		return false;
	}

	return true;
}

bool DataBase::create()
{
	bool res;

	if(!isValid())			return false;
	if(mFileName.isEmpty())	return false;

	if(QFile::exists(mFileName)) {
		if(!QFile::remove(mFileName)) return false;
	}

	mHandle.setDatabaseName(mFileName);
	mHandle.open();

	if(!isOpen()) return false;

	QSqlQuery query(mHandle);
	if(!query.exec("PRAGMA foreign_keys = OFF")) {
		close();
		return false;
	}

	res = true;
	res = res && query.exec(SettingsRecord::getTableDefinition());
	res = res && query.exec(EntryRecord::getTableDefinition());
	res = res && query.exec(AudioDetailRecord::getTableDefinition());
	res = res && query.exec(VideoDetailRecord::getTableDefinition());
	res = res && query.exec(SubtitleDetailRecord::getTableDefinition());
	res = res && query.exec(ImageDetailRecord::getTableDefinition());
	res = res && query.exec(FolderRecord::getTableDefinition());
	res = res && query.exec(ThumbnailRecord::getTableDefinition());
	res = res && query.exec("PRAGMA foreign_keys = ON");

	if(!res) {
		close();
		return false;
	}

	resetSettings();
	mSettings->setThumbnailAspect(true);
	mSettings->setThumbnailCompression(50);
	mSettings->setThumbnailWidth(64);
	mSettings->setThumbnailHeight(64);
	mSettings->setThumbnailsPerVideo(15);

	return mSettings->save();
}

void DataBase::close()
{
	if(!isOpen()) return;

	if(mActiveTransaction) rollback();

	mHandle.close();
}

bool DataBase::beginTransaction()
{
	if(mActiveTransaction)	   return false;
	if(!isOpen())			   return false;
	if(!mHandle.transaction()) return false;

	mActiveTransaction = true;

	return true;
}

bool DataBase::commit()
{
	if(!mActiveTransaction) return false;
	if(!isOpen())			return false;
	if(!mHandle.commit())	return false;

	mActiveTransaction = false;

	return true;
}

bool DataBase::rollback()
{
	if(!mActiveTransaction) return false;
	if(!isOpen())			return false;
	if(!mHandle.rollback()) return false;

	mActiveTransaction = false;

	return true;
}

DataBase::Id DataBase::getFolderID(const QString &name, Id parent)
{
	QSqlQuery query = newQuery();
	Id        res   = FolderRecord::TopLevel;

	if(!isOpen()) return FolderRecord::TopLevel;

	FolderRecord::prepareFullSelectQueryByNameAndParent(query, name, parent);
	if(!query.exec()) return FolderRecord::TopLevel;

	if(query.next()) {
		res = query.value(0).toLongLong();
	}
	query.finish();

	return res;
}

DataBase::Id DataBase::resolveFolderPath(const QString &rootname, const QString &path, int roottype, bool addMissing)
{
	QDir			dir(path);
    QStringList		folders = QDir::toNativeSeparators(dir.path()).split(QDir::separator(), Qt::SkipEmptyParts);
	FolderRecord	newRec(this);
	Id				currentId;
	Id				res = FolderRecord::TopLevel;

	currentId = getFolderID(rootname, FolderRecord::TopLevel);
	if(currentId == FolderRecord::TopLevel) {
		if(addMissing) {
			newRec.setName(rootname);
			newRec.setParent(FolderRecord::TopLevel);
			newRec.setType((FolderRecord::Type)roottype);
			if(!newRec.save()) return res;
			currentId = newRec.getId();
		}
	}

	if(!path.isEmpty()) {
		if(currentId != FolderRecord::TopLevel) {
			for(int i = 0; i < folders.size(); ++i) {
				Id id = getFolderID(folders.at(i), currentId);
				if(id == FolderRecord::TopLevel) {
					if(addMissing) {
						newRec.clear();
						newRec.setName(folders.at(i));
						newRec.setParent(currentId);
						newRec.setType(FolderRecord::FR_FOLDER);
						if(!newRec.save()) return res;
						currentId = newRec.getId();
					} else {
						break;
					}
				} else {
					currentId = id;
				}
			}
		}
	}

	res = currentId;

	return res;
}

bool DataBase::folderExists(const QString &name, Id parent)
{
	if(getFolderID(name, parent) == FolderRecord::TopLevel) return false;
	return true;
}

DataBase::Id DataBase::getFirstThumbID(Id entry)
{
	QSqlQuery query = newQuery();
	Id        res   = 0;

	if(!isOpen()) return 0;

	ThumbnailRecord::prepareFullSelectQueryByEntry(query, entry, 1);
	if(!query.exec()) return 0;

	if(query.next()) {
		res = query.value(0).toLongLong();
	}
	query.finish();

	return res;
}
