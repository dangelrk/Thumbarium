// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

class DataBase;

// Encryption of a catalog, decided when it is made. Pictures and personal
// details are encrypted with a random key (XChaCha20-Poly1305); that key is in
// the catalog, encrypted with a key made from the password (Argon2id).
// Without a password everything passes through unchanged.
//
// Once a catalog is unlocked, the program remembers its key until forget(), so
// that jobs can open the catalog as well.
class Cipher
{
	public:
		enum Result {
			Ready,				// unlocked, or not encrypted
			PasswordNeeded,
			PasswordWrong,
			NoMemory,			// making a key from the password takes 128 MiB
			Broken
		};
		static const int MinimumLength = 8;		// of a new password

		~Cipher();

		static const char *tableDefinition();

		// both write to the catalog, the caller has to start a transaction
		Result create(DataBase *db, const QString &password);
		Result changePassword(DataBase *db, const QString &from, const QString &to);

		Result load(DataBase *db, const QString &password);
		bool   isActive() const { return !mKey.isEmpty(); }
		const QByteArray &catalog() const { return mCatalog; }

		static void forget(const QByteArray &catalog);

		// The other way: SQLite encrypts the whole file, names and all, and this class passes
		// everything through. The key is made from the password and the salt, which are the
		// first bytes of the file. Without a password: the one that is remembered.
		static const int SaltSize = 16;
		static QByteArray newSalt();
		static Result	  fileKey(const QByteArray &salt, const QString &password, QByteArray &key);
		static void		  rememberFile(const QByteArray &salt, const QByteArray &key);
		static void		  forgetFile(const QByteArray &salt);
		static void		  wipe(QByteArray &data);

		// with a key of one's own, see seal() and open()
		static QByteArray				 sealWith(const QByteArray &key, const QByteArray &plain, const QByteArray &context);
		static std::optional<QByteArray> openWith(const QByteArray &key, const QByteArray &sealed, const QByteArray &context);
		static QByteArray				 derive(const QByteArray &key, const QByteArray &purpose);		// another key

		// "context" says what the data belongs to: moved to another place in the
		// catalog it can no longer be opened
		QByteArray				  seal(const QByteArray &plain, const QByteArray &context) const;
		std::optional<QByteArray> open(const QByteArray &sealed, const QByteArray &context) const;

		// same input, same output, but only in this catalog
		QByteArray hash(const QByteArray &data) const;

	private:
		QByteArray mCatalog;		// random name of an encrypted catalog
		QByteArray mKey;

		void clear();
};
