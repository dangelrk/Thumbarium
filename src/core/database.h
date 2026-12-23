// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QCoreApplication>
#include <QSqlDatabase>
#include <QSqlQuery>

class SettingsRecord;

class DataBase
{
	Q_DECLARE_TR_FUNCTIONS(DataBase)

	public:
		typedef qint64 Id;

		DataBase();
		~DataBase();

		DataBase(const DataBase &) = delete;
		DataBase &operator=(const DataBase &) = delete;

		inline void setFile(const QString &filename) { this->mFileName = filename; }

		inline const QString &file() const { return mFileName; }
		inline const QString &errorText() const { return mError; }

		inline bool isOpen()  const { return mHandle.isOpen();  }
		inline bool isValid() const { return mHandle.isValid(); }
		inline bool transactionActive() const { return mActiveTransaction; }

		inline QSqlQuery newQuery() { return QSqlQuery(mHandle); }

		bool init();
		bool open();
		bool create();
		void close();

		bool beginTransaction();
		bool commit();
		bool rollback();

		inline SettingsRecord *getSettings() const { return mSettings; }

		Id		resolveFolderPath(const QString &rootname, const QString &path, int roottype = 0, bool addMissing = false);
		bool	folderExists(const QString &name, Id parent);
		Id		getFirstThumbID(Id entry);

	private:
		QString			 mFileName;
		QString			 mConnName;
		QSqlDatabase	 mHandle;
		bool			 mActiveTransaction;
		SettingsRecord	*mSettings;

		QString	mError;

		void	resetSettings();
		bool	prepareConnection();
		int		pragma(const QString &name);
		Id		getFolderID(const QString &name, Id parent);

};
