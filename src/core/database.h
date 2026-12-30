// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QCoreApplication>
#include <QSqlDatabase>
#include <QSqlQuery>

#include "cipher.h"

#include <functional>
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
		// What a password protects: pictures and personal details, or all of the file
		enum Protection {
			Content,
			WholeFile
		};
		bool create(const QString &password = QString(), Protection protection = Content);		// empty: not encrypted
		static bool isWhollyEncrypted(const QString &fileName);
		bool isWhollyEncrypted() const { return !mSalt.isEmpty(); }
		bool isProtected() const { return isWhollyEncrypted() || mCipher.isActive(); }		// at least a part of it
		QByteArray settingsKey() const;		// empty if it is not wholly encrypted

		// Writes all of it into a new file that is wholly encrypted, and compares both.
		// "password": of this catalog, "progress": 0..1, returns false to stop. If it fails
		// or was stopped, nothing is left of the new file.
		bool writeEncrypted(const QString &fileName, const QString &password, const QString &newPassword, const std::function<bool(double)> &progress);
		// Puts it in its place, in one step. "replace": there is one already, which must not have
		// changed since this began. Nobody may have either open; for a while it is tried again.
		static bool exchange(const QString &written, const QString &target, bool replace, const std::function<bool()> &wanted, QString &error);
		static void forgetPassword(const QString &fileName);		// of a file nobody has open
		bool needsPassword() const { return mNeedsPassword; }

		const Cipher  &cipher() const { return mCipher; }
		Cipher::Result changePassword(const QString &from, const QString &to);

		void close();
		bool sharesPassword(const DataBase &other) const { return (mSalt == other.mSalt) && (mCipher.catalog() == other.mCipher.catalog()); }
		void forgetPassword();		// nobody can open it any more without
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

		QByteArray	mSalt;		// of a wholly encrypted file

		bool	unlock(const QByteArray &key);
		void	resetSettings();
		bool	createTables(const QString &password, Protection protection);
		bool	replaceBy(const QString &fileName);
		bool	prepareConnection(QSqlQuery &query);
		int		pragma(const QString &name);
		bool	execute(const char *sql);
		Id		getFolderID(const QString &name, Id parent);

};
