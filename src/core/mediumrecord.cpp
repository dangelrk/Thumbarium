// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "mediumrecord.h"

#include <QDateTime>
#include <QDir>
#include <QStorageInfo>
#include <QVariant>

#if defined(Q_OS_WIN)
#include <qt_windows.h>
#elif defined(Q_OS_MACOS)
#include <sys/attr.h>
#include <sys/mount.h>
#include <unistd.h>
#include <uuid/uuid.h>
#endif

// Every formatted volume and every pressed or burnt disc carries a number that
// differs from others in practice. Empty if the system does not tell.
static QString volumeSerial(const QStorageInfo &volume)
{
#if defined(Q_OS_WIN)
	DWORD		  serial = 0;
	const QString root	 = QDir::toNativeSeparators(volume.rootPath().endsWith('/') ? volume.rootPath() : volume.rootPath() + '/');

	if(GetVolumeInformationW(reinterpret_cast<const wchar_t *>(root.utf16()), nullptr, 0, &serial, nullptr, nullptr, nullptr, 0) && (serial != 0)) {
		return QString("%1").arg(static_cast<quint32>(serial), 8, 16, QChar('0')).toUpper();
	}
#elif defined(Q_OS_MACOS)
	struct attrlist request = {};
	struct {
		u_int32_t length;
		uuid_t	  uuid;
	} __attribute__((aligned(4), packed)) reply = {};

	request.bitmapcount = ATTR_BIT_MAP_COUNT;
	request.volattr		= ATTR_VOL_INFO | ATTR_VOL_UUID;
	if((getattrlist(volume.rootPath().toUtf8().constData(), &request, &reply, sizeof(reply), 0) == 0) && !uuid_is_null(reply.uuid)) {
		uuid_string_t text;
		uuid_unparse_upper(reply.uuid, text);
		return QString::fromLatin1(text);
	}
#elif defined(Q_OS_LINUX)
	const QString device = QFileInfo(QString::fromLocal8Bit(volume.device())).canonicalFilePath();

	if(!device.isEmpty()) {
		const QFileInfoList links = QDir("/dev/disk/by-uuid").entryInfoList(QDir::Files | QDir::System);
		for(const QFileInfo &link : links) {
			if(link.canonicalFilePath() == device) return link.fileName();
		}
	}
#else
	Q_UNUSED(volume)
#endif
	return QString();
}

const char *MediumRecord::tableDefinition()
{
	return "CREATE TABLE Medium (folder INTEGER PRIMARY KEY REFERENCES Folder (id) ON DELETE CASCADE, path TEXT, label TEXT, serial TEXT, "
		   "filesystem TEXT, size INTEGER, subpath TEXT, scanned INTEGER)";
}

bool MediumRecord::load(DataBase *db, DataBase::Id folderId)
{
	QSqlQuery query = db->newQuery();

	query.prepare("SELECT folder, path, label, serial, filesystem, size, subpath, scanned FROM Medium WHERE folder = ?");
	query.addBindValue(folderId);
	if(!query.exec() || !query.next()) return false;

	folder	   = query.value(0).toLongLong();
	path	   = query.value(1).toString();
	label	   = query.value(2).toString();
	serial	   = query.value(3).toString();
	fileSystem = query.value(4).toString();
	size	   = query.value(5).toLongLong();
	subPath	   = query.value(6).toString();
	scanned	   = query.value(7).toLongLong();

	return true;
}

bool MediumRecord::save(DataBase *db) const
{
	QSqlQuery query = db->newQuery();

	query.prepare("INSERT OR REPLACE INTO Medium (folder, path, label, serial, filesystem, size, subpath, scanned) VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
	query.addBindValue(folder);
	query.addBindValue(path);
	query.addBindValue(label);
	query.addBindValue(serial);
	query.addBindValue(fileSystem);
	query.addBindValue(size);
	query.addBindValue(subPath);
	query.addBindValue(scanned);

	return query.exec();
}

MediumRecord MediumRecord::fromPath(const QString &directory)
{
	MediumRecord	   medium;
	const QStorageInfo volume(directory);

	medium.path		  = QDir(directory).absolutePath();
	medium.label	  = volume.name();
	medium.serial	  = volumeSerial(volume);
	medium.fileSystem = QString::fromLatin1(volume.fileSystemType());
	medium.size		  = volume.bytesTotal();
	medium.subPath	  = QDir(volume.rootPath()).relativeFilePath(QDir(directory).canonicalPath());

	return medium;
}

bool MediumRecord::isOptical() const
{
	const QString type = fileSystem.toLower();

	return (type == "cdfs") || (type == "udf") || (type == "iso9660") || (type == "cd9660") || (type == "cddafs");
}

bool MediumRecord::isSameVolume(const MediumRecord &other) const
{
	// Linux writes "ABCD-1234" where Windows has "ABCD1234"
	const auto plain = [](QString text) { return text.remove('-').toUpper(); };
	const QString mine = plain(serial), others = plain(other.serial);

	if(!mine.isEmpty() && !others.isEmpty()) {
		if(mine.size() == others.size()) return mine == others;

		// NTFS has 16 digits, of which Windows tells the last 8
		const QString &longer = (mine.size() > others.size()) ? mine : others;
		const QString &shorter = (mine.size() > others.size()) ? others : mine;
		if((longer.size() == 16) && (shorter.size() == 8) && longer.endsWith(shorter)) return true;
	}

	// different systems count differently, then only the rest can decide
	return (label == other.label) && (size == other.size);
}

QString MediumRecord::locate() const
{
	// the usual case first: still at the same place
	if(!path.isEmpty() && QDir(path).exists() && isSameVolume(fromPath(path))) return path;

	const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
	for(const QStorageInfo &volume : volumes) {
		if(!volume.isValid() || !volume.isReady()) continue;

		const QString candidate = QDir::cleanPath(QDir(volume.rootPath()).filePath(subPath));
		if(QDir(candidate).exists() && isSameVolume(fromPath(candidate))) return candidate;
	}

	return QString();
}
