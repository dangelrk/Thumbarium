// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QCoreApplication>
#include <QSqlDatabase>
#include <QSqlQuery>

#include "cipher.h"

#include <memory>

class CatalogSettings;
class WriteTurn;

class DataBase
{
	Q_DECLARE_TR_FUNCTIONS(DataBase)

	public:
		typedef qint64 Id;

		// Larger than usual: over a network every page is a way of its own
		static const int PageSize = 16384;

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
		// An encrypted catalog needs its password once, then the program knows it.
		// If open() fails, needsPassword() tells whether another try makes sense.
		bool open(const QString &password = QString());
		bool create(const QString &password = QString());		// empty: not encrypted
		bool needsPassword() const { return mNeedsPassword; }

		const Cipher  &cipher() const { return mCipher; }
		Cipher::Result changePassword(const QString &from, const QString &to);

		void close();
		// opens it again if the connection was lost, e.g. to a network drive
		bool revive();

		// At once for writing: two programs that both read first could not go on.
		// Within this program everybody gets a turn, in the order of asking.
		bool beginTransaction();
		// The last transaction failed because another program holds the catalog
		bool isBusy() const { return mBusy; }
		bool checkBusy();		// whether it does right now
		// How long to wait for another program, before open(). Nothing can be cancelled meanwhile.
		void setPatience(int ms) { mPatience = ms; }
		int	 patience() const { return mPatience; }
		bool commit();
		bool rollback();

		inline CatalogSettings *getSettings() const { return mSettings; }

		Id		resolveFolderPath(const QString &rootname, const QString &path, int roottype = 0, bool addMissing = false);
		bool	folderExists(const QString &name, Id parent);
		Id		getFirstThumbID(Id entry);

	private:
		QString			 mFileName;
		QString			 mConnName;
		QSqlDatabase	 mHandle;
		bool			 mActiveTransaction;
		bool			 mBusy = false;
		int				 mPatience = 30000;
		CatalogSettings	*mSettings;
		std::shared_ptr<WriteTurn> mTurn;		// held during a transaction

		bool	enterTurn();
		void	leaveTurn();

		Cipher	mCipher;
		bool	mNeedsPassword = false;
		QString	mError;

		void	resetSettings();
		bool	createTables(const QString &password);
		bool	replaceBy(const QString &fileName);
		bool	prepareConnection(QSqlQuery &query);
		int		pragma(const QString &name);
		bool	execute(const char *sql);
		Id		getFolderID(const QString &name, Id parent);

};
