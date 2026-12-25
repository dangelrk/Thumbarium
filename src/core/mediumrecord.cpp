// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "mediumrecord.h"

#include "drive.h"

#include <QDateTime>
#include <QDir>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QThread>
#include <QUuid>
#include <QVariant>

#include <algorithm>
#include <utility>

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
	return "CREATE TABLE Medium (folder INTEGER PRIMARY KEY REFERENCES Folder (id) ON DELETE CASCADE, path TEXT, label TEXT, serialwindows TEXT, serialmacos TEXT, seriallinux TEXT, "
		   "filesystem TEXT, size INTEGER, subpath TEXT, scanned INTEGER, mark TEXT, markname TEXT)";
}

bool MediumRecord::load(DataBase *db, DataBase::Id folderId)
{
	QSqlQuery query = db->newQuery();

	query.prepare("SELECT folder, path, label, filesystem, size, subpath, scanned, serialwindows, serialmacos, seriallinux, mark, markname FROM Medium WHERE folder = ?");
	query.addBindValue(folderId);
	if(!query.exec() || !query.next()) return false;

	folder	   = query.value(0).toLongLong();
	path	   = query.value(1).toString();
	label	   = query.value(2).toString();
	fileSystem = query.value(3).toString();
	size	   = query.value(4).toLongLong();
	subPath	   = query.value(5).toString();
	scanned	   = query.value(6).toLongLong();
	for(int i = 0; i < SystemCount; i++) serials[i] = query.value(7 + i).toString();
	mark	 = query.value(7 + SystemCount).toString();
	markName = query.value(8 + SystemCount).toString();

	return true;
}

bool MediumRecord::save(DataBase *db) const
{
	QSqlQuery query = db->newQuery();

	query.prepare("INSERT OR REPLACE INTO Medium (folder, path, label, filesystem, size, subpath, scanned, serialwindows, serialmacos, seriallinux, mark, markname) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
	query.addBindValue(folder);
	query.addBindValue(path);
	query.addBindValue(label);
	query.addBindValue(fileSystem);
	query.addBindValue(size);
	query.addBindValue(subPath);
	query.addBindValue(scanned);
	for(const QString &serial : serials) query.addBindValue(serial);
	query.addBindValue(mark);
	query.addBindValue(markName);

	return query.exec();
}

static const char *MarkHead = "Thumbarium medium";

QString MediumRecord::readMark(const QString &directory, const QString &name)
{
	if(name.isEmpty()) return QString();

	QFile file(QDir(directory).filePath(name));
	if(!QFileInfo(file.fileName()).isFile() || !file.open(QIODevice::ReadOnly)) return QString();
	const QList<QByteArray> lines = file.read(1000).split('\n');
	if((lines.size() < 2) || (lines.at(0).trimmed() != MarkHead)) return QString();
	const QUuid id = QUuid::fromString(QString::fromLatin1(lines.at(1).trimmed()));
	return id.isNull() ? QString() : id.toString(QUuid::WithoutBraces);
}

bool MediumRecord::writeMark(const QString &directory, const QString &name, const QString &mark)
{
	QFile file(QDir(directory).filePath(name));

	if(!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
	const QByteArray text = QByteArray(MarkHead) + "\n" + mark.toLatin1() + "\n\nThumbarium recognizes this medium by this file, for example on a network drive.\nWithout it nothing is lost, it is made again by refreshing the medium.\n";
	const bool		 ok	  = (file.write(text) == text.size()) && file.flush();
	file.close();
	if(!ok) {
		file.remove();
		return false;
	}
#ifdef Q_OS_WIN
	SetFileAttributesW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(file.fileName()).utf16()), FILE_ATTRIBUTE_HIDDEN);
#endif
	return true;
}

bool MediumRecord::removeMark(const QString &directory, const QString &name)
{
	return !readMark(directory, name).isEmpty() && QFile::remove(QDir(directory).filePath(name));
}

QString MediumRecord::newMark()
{
	return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

void MediumRecord::setMark(const QString &name, const QString &number)
{
	mark	 = number;
	markName = number.isEmpty() ? QString() : name;
}

MediumRecord MediumRecord::fromPath(const QString &directory, const QString &markName)
{
	MediumRecord	   medium;
	const QStorageInfo volume(directory);

	medium.path		  = QDir(directory).absolutePath();
	medium.label	  = volume.name();
	medium.serials[thisSystem()] = volumeSerial(volume);
	medium.fileSystem = QString::fromLatin1(volume.fileSystemType());
	medium.size		  = volume.bytesTotal();
	medium.subPath	  = QDir(volume.rootPath()).relativeFilePath(QDir(directory).canonicalPath());

	// It would be that of the share, whatever disk is behind it
	medium.network = Drive::isNetwork(directory);
	if(medium.network) medium.serials[thisSystem()].clear();
	medium.setMark(markName, readMark(directory, markName));

	return medium;
}

bool MediumRecord::isOptical() const
{
	const QString type = fileSystem.toLower();

	return (type == "cdfs") || (type == "udf") || (type == "iso9660") || (type == "cd9660") || (type == "cddafs");
}

MediumRecord::System MediumRecord::thisSystem()
{
#if defined(Q_OS_WIN)
	return Windows;
#elif defined(Q_OS_MACOS)
	return MacOS;
#else
	return Linux;
#endif
}

// Windows and Linux read the same number from FAT and NTFS, but write it differently
static MediumRecord::Match compareWindowsLinux(const QString &windows, const QString &linuxId)
{
	static const QRegularExpression fat("^[0-9A-F]{4}-[0-9A-F]{4}$", QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression ntfs("^[0-9A-F]{16}$", QRegularExpression::CaseInsensitiveOption);

	// NTFS has 16 digits, of which Windows tells the last 8. Everything else is
	// another number, e.g. the date of a CD.
	if((windows.size() != 8) || !(fat.match(linuxId).hasMatch() || ntfs.match(linuxId).hasMatch())) return MediumRecord::Unsure;
	return QString(linuxId).remove('-').endsWith(windows, Qt::CaseInsensitive) ? MediumRecord::Same : MediumRecord::Different;
}

MediumRecord::Match MediumRecord::matchSerials(const MediumRecord &other) const
{
	if(!mark.isEmpty() && !other.mark.isEmpty()) {
		if(mark != other.mark) return Different;
		// The file is copied together with all others. On local disks that shows.
		for(int i = 0; i < SystemCount; i++) if(!serials[i].isEmpty() && !other.serials[i].isEmpty() && (serials[i].compare(other.serials[i], Qt::CaseInsensitive) != 0)) return Different;
		return Same;
	}
	// the same system decides, if it knows both
	bool known = false;
	for(int i = 0; i < SystemCount; i++) {
		if(serials[i].isEmpty() || other.serials[i].isEmpty()) continue;
		if(serials[i].compare(other.serials[i], Qt::CaseInsensitive) != 0) return Different;
		known = true;
	}
	// Without its file it may be a copy, or a folder above the right one
	if(known) return mark.isEmpty() ? Same : Unsure;
	if(isOptical() || other.isOptical()) return Unsure;

	for(const auto &pair : {std::make_pair(serials[Windows], other.serials[Linux]), std::make_pair(other.serials[Windows], serials[Linux])}) {
		const Match result = compareWindowsLinux(pair.first, pair.second);
		if(result != Unsure) return ((result == Same) && !mark.isEmpty()) ? Unsure : result;
	}
	return Unsure;
}

// Without a name every system shows something else
static QString realLabel(const QString &label)
{
	const QString name = label.trimmed().toUpper();

	return ((name == "NO NAME") || (name == "UNTITLED")) ? QString() : name;
}

MediumRecord::Match MediumRecord::match(const MediumRecord &other) const
{
	const Match bySerial = matchSerials(other);
	if(bySerial != Unsure) return bySerial;

	// Systems do not count the size in quite the same way
	const QString one = realLabel(label), two = realLabel(other.label);
	const bool	  sameLabel = one.isEmpty() || two.isEmpty() || (one == two);
	const bool	  sameSize	= (qAbs(size - other.size) <= qMax(size, other.size) / 50);
	return (sameLabel && sameSize) ? Unsure : Different;
}

void MediumRecord::addSerials(const MediumRecord &other)
{
	for(int i = 0; i < SystemCount; i++) {
		if(serials[i].isEmpty()) serials[i] = other.serials[i];
	}
}

// Network and subst drives of Windows show the number of the disk behind them, so
// the same disk can seem to be there several times
bool MediumRecord::isReal(const QString &path)
{
#ifdef Q_OS_WIN
	return QStorageInfo(path).device().startsWith("\\\\?\\Volume{");
#else
	Q_UNUSED(path)
	return true;
#endif
}

std::optional<bool> MediumRecord::isSameFolder(const QString &one, const QString &two)
{
	const QString name = ".thumbarium-" + newMark() + ".part";
	QFile		  file(QDir(one).filePath(name));

	if(!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return std::nullopt;
	file.close();
	bool same = false;
	for(int i = 0; !same && (i < 6); i++) {		// some systems remember for a moment what is in a folder
		if(i > 0) QThread::msleep(300);
		same = QFileInfo::exists(QDir(two).filePath(name));
	}
	file.remove();
	return same;
}

QList<MediumRecord::Place> MediumRecord::locateOnce() const
{
	QList<Place> result;
	const QList<Place> places = locate();

	for(const Place &place : places) {
		const bool twin = (place.match == Same) && std::any_of(result.cbegin(), result.cend(), [&place](const Place &other) { return isSameFolder(place.path, other.path).value_or(false); });
		if(!twin) result << place;
	}
	return result;
}

QList<MediumRecord::Place> MediumRecord::locate(bool quick) const
{
	// still where it was; otherwise all drives are asked, which can take a while
	if(!path.isEmpty() && (quick || (!isReal(path) && mark.isEmpty())) && QDir(path).exists() && (match(at(path)) == Same)) return {Place{path, Same}};

	QList<Place> certain, unsure, indirect;
	QStringList	 seen, devices;

	// the usual case first: still at the same place
	QStringList candidates;
	if(!path.isEmpty()) candidates << path;
	const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
	for(const QStorageInfo &volume : volumes) {
		if(!volume.isValid() || !volume.isReady()) continue;
		candidates << QDir::cleanPath(QDir(volume.rootPath()).filePath(subPath));
		if(mark.isEmpty()) continue;
		// A server may show a disk as a folder of its share, or a folder of the disk as a
		// share. The file tells which one it is.
		const QDir	root(volume.rootPath());
		QStringList ends = {"."};
		for(QString rest = QDir::cleanPath(subPath); !rest.isEmpty() && (rest != "."); rest = rest.contains('/') ? rest.section('/', 1) : QString()) ends << rest;
		QStringList starts = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot).mid(0, 200);
		starts.prepend(".");
		for(const QString &start : std::as_const(starts)) for(const QString &end : std::as_const(ends)) {
			const QString place = QDir::cleanPath(root.filePath(start + '/' + end));
			if(!candidates.contains(place) && (readMark(place, markName) == mark)) candidates << place;
		}
	}

	for(const QString &candidate : std::as_const(candidates)) {
		const QString real = QDir(candidate).canonicalPath();
		if(real.isEmpty() || seen.contains(real)) continue;
		seen << real;

		const Match result = match(at(candidate));
		if(result == Unsure) unsure << Place{candidate, Unsure};
		if(result != Same) continue;

		// The same folder in another way or a copy of it: only trying it out would tell
		if(!mark.isEmpty()) {
			certain << Place{candidate, Same};
			continue;
		}
		// one volume can be mounted at several places
		const QString device = QString::fromUtf8(QStorageInfo(candidate).device());
		if(!isReal(candidate)) {
			indirect << Place{candidate, Same};
			continue;
		}
		if(!device.isEmpty() && devices.contains(device)) continue;
		devices << device;
		certain << Place{candidate, Same};
	}

	if(!certain.isEmpty()) return certain;
	return indirect.isEmpty() ? unsure : indirect;
}
