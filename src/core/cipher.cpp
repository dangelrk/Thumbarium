// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "cipher.h"

#include "database.h"

#include "monocypher.h"

#include <QHash>
#include <QMutex>
#include <QRandomGenerator>
#include <QVariant>

#include <cstdlib>
#include <cstring>
#include <memory>

static const int KeySize   = 32;
static const int NonceSize = 24;
static const int MacSize   = 16;

// what a guess of the password costs: 128 MiB, three times over
static const int Memory = 128 * 1024;		// KiB
static const int Passes = 3;

static const uint8_t *bytes(const QByteArray &data)
{
	return reinterpret_cast<const uint8_t *>(data.constData());
}

static uint8_t *bytes(QByteArray &data)
{
	return reinterpret_cast<uint8_t *>(data.data());
}

void Cipher::wipe(QByteArray &data)
{
	if(!data.isEmpty()) crypto_wipe(data.data(), static_cast<size_t>(data.size()));
	data.clear();
}

// from the operating system
static QByteArray randomBytes(int size)
{
	QByteArray data(size, Qt::Uninitialized);

	QRandomGenerator::system()->generate(data.begin(), data.end());
	return data;
}

QByteArray Cipher::sealWith(const QByteArray &key, const QByteArray &plain, const QByteArray &context)
{
	const QByteArray nonce = randomBytes(NonceSize);
	QByteArray		 result(NonceSize + MacSize + plain.size(), Qt::Uninitialized);
	uint8_t			*out = bytes(result);

	memcpy(out, nonce.constData(), NonceSize);
	crypto_aead_lock(out + NonceSize + MacSize, out + NonceSize, bytes(key), bytes(nonce), bytes(context), static_cast<size_t>(context.size()), bytes(plain), static_cast<size_t>(plain.size()));

	return result;
}

std::optional<QByteArray> Cipher::openWith(const QByteArray &key, const QByteArray &sealed, const QByteArray &context)
{
	const qsizetype size = sealed.size() - NonceSize - MacSize;
	if(size < 0) return std::nullopt;

	QByteArray	   plain(size, Qt::Uninitialized);
	const uint8_t *in = bytes(sealed);
	if(crypto_aead_unlock(bytes(plain), in + NonceSize, bytes(key), in, bytes(context), static_cast<size_t>(context.size()), in + NonceSize + MacSize, static_cast<size_t>(size)) != 0) return std::nullopt;

	return plain;
}

// Empty if there is not enough memory
static QByteArray keyFrom(const QString &password, const QByteArray &salt, int memory, int passes)
{
	// the same password may be spelled with other code points on another system
	QByteArray text = password.normalized(QString::NormalizationForm_KC).toUtf8();
	const std::unique_ptr<void, decltype(&std::free)> work(std::malloc(static_cast<size_t>(memory) * 1024), &std::free);
	if(work == nullptr) return QByteArray();

	crypto_argon2_config config = {};
	config.algorithm = CRYPTO_ARGON2_ID;
	config.nb_blocks = static_cast<uint32_t>(memory);
	config.nb_passes = static_cast<uint32_t>(passes);
	config.nb_lanes	 = 1;
	crypto_argon2_inputs inputs = {};
	inputs.pass		 = bytes(std::as_const(text));
	inputs.pass_size = static_cast<uint32_t>(text.size());
	inputs.salt		 = bytes(salt);
	inputs.salt_size = static_cast<uint32_t>(salt.size());

	QByteArray key(KeySize, Qt::Uninitialized);
	crypto_argon2(bytes(key), KeySize, work.get(), config, inputs, crypto_argon2_no_extras);
	Cipher::wipe(text);

	return key;
}

namespace
{
	struct Known {
		QMutex						  mutex;
		QHash<QByteArray, QByteArray> keys;		// by catalog
	};
}

// "salt" of a file: never the random name of a catalog of the other kind
static QByteArray fileName(const QByteArray &salt)
{
	return "file/" + salt;
}

static Known &known()
{
	static Known keys;

	return keys;
}

// A copy of its own: the shared one of QByteArray would be wiped for all
static QByteArray copyOf(const QByteArray &key)
{
	return QByteArray(key.constData(), key.size());
}

static void remember(const QByteArray &catalog, const QByteArray &key)
{
	QMutexLocker lock(&known().mutex);

	if(!known().keys.contains(catalog)) known().keys.insert(catalog, copyOf(key));
}

void Cipher::forget(const QByteArray &catalog)
{
	QMutexLocker lock(&known().mutex);
	const auto	 it = known().keys.find(catalog);

	if(it == known().keys.end()) return;
	Cipher::wipe(*it);
	known().keys.erase(it);
}

QByteArray Cipher::derive(const QByteArray &key, const QByteArray &purpose)
{
	QByteArray result(KeySize, Qt::Uninitialized);

	crypto_blake2b_keyed(bytes(result), KeySize, bytes(key), static_cast<size_t>(key.size()), bytes(purpose), static_cast<size_t>(purpose.size()));
	return result;
}

QByteArray Cipher::newSalt()
{
	return randomBytes(SaltSize);
}

// Memory and Passes are nowhere in the file: another value would be another format
Cipher::Result Cipher::fileKey(const QByteArray &salt, const QString &password, QByteArray &key)
{
	if(salt.size() != SaltSize) return Broken;
	if(password.isEmpty()) {
		QMutexLocker lock(&known().mutex);
		key = copyOf(known().keys.value(fileName(salt)));
		return key.isEmpty() ? PasswordNeeded : Ready;
	}
	key = keyFrom(password, salt, Memory, Passes);
	return key.isEmpty() ? NoMemory : Ready;
}

void Cipher::rememberFile(const QByteArray &salt, const QByteArray &key)
{
	remember(fileName(salt), key);
}

void Cipher::forgetFile(const QByteArray &salt)
{
	forget(fileName(salt));
}

Cipher::~Cipher()
{
	clear();
}

void Cipher::clear()
{
	Cipher::wipe(mKey);
	mCatalog.clear();
}

const char *Cipher::tableDefinition()
{
	return "CREATE TABLE Protection (id INTEGER PRIMARY KEY, catalog BLOB NOT NULL, salt BLOB NOT NULL, memory INTEGER NOT NULL, passes INTEGER NOT NULL, sealedkey BLOB NOT NULL)";
}

static Cipher::Result saveKey(DataBase *db, const QByteArray &catalog, const QByteArray &key, const QString &password)
{
	const QByteArray salt	 = randomBytes(16);
	QByteArray		 wrapper = keyFrom(password, salt, Memory, Passes);
	if(wrapper.isEmpty()) return Cipher::NoMemory;

	const QByteArray sealed = Cipher::sealWith(wrapper, key, "key/" + catalog);
	Cipher::wipe(wrapper);

	QSqlQuery query = db->newQuery();
	query.prepare("INSERT OR REPLACE INTO Protection (id, catalog, salt, memory, passes, sealedkey) VALUES (1, ?, ?, ?, ?, ?)");
	query.addBindValue(catalog);
	query.addBindValue(salt);
	query.addBindValue(Memory);
	query.addBindValue(Passes);
	query.addBindValue(sealed);

	return query.exec() ? Cipher::Ready : Cipher::Broken;
}

Cipher::Result Cipher::create(DataBase *db, const QString &password)
{
	clear();
	if(password.isEmpty()) {
		// said explicitly: a lost row must not pass for "not encrypted"
		return db->newQuery().exec("INSERT INTO Protection (id, catalog, salt, memory, passes, sealedkey) VALUES (1, x'', x'', 0, 0, x'')") ? Ready : Broken;
	}

	mCatalog = randomBytes(16);
	mKey	 = randomBytes(KeySize);
	const Result result = saveKey(db, mCatalog, mKey, password);
	if(result == Ready) remember(mCatalog, mKey);
	else				clear();

	return result;
}

// Reads the key with the password; no password: with what is remembered
static Cipher::Result readKey(DataBase *db, const QString &password, QByteArray &catalog, QByteArray &key)
{
	QSqlQuery query = db->newQuery();

	if(!query.exec("SELECT catalog, salt, memory, passes, sealedkey FROM Protection WHERE id = 1")) return Cipher::Broken;
	if(!query.next()) return Cipher::Broken;

	catalog = query.value(0).toByteArray();
	const QByteArray salt	= query.value(1).toByteArray(), sealed = query.value(4).toByteArray();
	const int		 memory = query.value(2).toInt(), passes = query.value(3).toInt();
	if(catalog.isEmpty() && sealed.isEmpty()) return Cipher::Ready;		// not encrypted
	// a damaged catalog must not claim all memory
	if((catalog.size() != 16) || (salt.size() != 16) || (memory < 1024) || (memory > 1024 * 1024) || (passes < 1) || (passes > 20)
	   || (sealed.size() != NonceSize + MacSize + KeySize)) return Cipher::Broken;

	if(password.isEmpty()) {
		QMutexLocker lock(&known().mutex);
		key = copyOf(known().keys.value(catalog));
		return key.isEmpty() ? Cipher::PasswordNeeded : Cipher::Ready;
	}

	QByteArray wrapper = keyFrom(password, salt, memory, passes);
	if(wrapper.isEmpty()) return Cipher::NoMemory;
	const std::optional<QByteArray> opened = Cipher::openWith(wrapper, sealed, "key/" + catalog);
	Cipher::wipe(wrapper);
	if(!opened) return Cipher::PasswordWrong;
	key = *opened;

	return Cipher::Ready;
}

Cipher::Result Cipher::load(DataBase *db, const QString &password)
{
	clear();

	const Result result = readKey(db, password, mCatalog, mKey);
	if(result != Ready)	 clear();
	else if(isActive()) remember(mCatalog, mKey);

	return result;
}

Cipher::Result Cipher::changePassword(DataBase *db, const QString &from, const QString &to)
{
	QByteArray catalog, key;

	if(!isActive() || to.isEmpty()) return Broken;
	if(from.isEmpty()) return PasswordWrong;
	const Result result = readKey(db, from, catalog, key);
	if(result == Ready) {
		// the old one must not stay in unused parts of the file
		QSqlQuery query = db->newQuery();
		const Result saved = ((key == mKey) && query.exec("PRAGMA secure_delete = ON")) ? saveKey(db, catalog, key, to) : Broken;
		Cipher::wipe(key);
		return saved;
	}
	return result;
}

QByteArray Cipher::seal(const QByteArray &plain, const QByteArray &context) const
{
	return isActive() ? sealWith(mKey, plain, context) : plain;
}

std::optional<QByteArray> Cipher::open(const QByteArray &sealed, const QByteArray &context) const
{
	if(!isActive()) return sealed;
	return openWith(mKey, sealed, context);
}

QByteArray Cipher::hash(const QByteArray &data) const
{
	if(!isActive() || data.isEmpty()) return data;

	QByteArray result(20, Qt::Uninitialized);
	crypto_blake2b_keyed(bytes(result), 20, bytes(mKey), KeySize, bytes(data), static_cast<size_t>(data.size()));

	return result;
}
