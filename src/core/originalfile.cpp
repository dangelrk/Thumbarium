// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "originalfile.h"

#include "folderlisting.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QUuid>

#include <filesystem>
#include <system_error>

#if defined(Q_OS_WIN)
#include <qt_windows.h>
#include <shellapi.h>
#else
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(Q_OS_LINUX)
#include <sys/syscall.h>
#endif
#endif

QString OriginalFile::nameProblem(const QString &name)
{
	static const QRegularExpression forbidden("[<>:\"/\\\\|?*\\x00-\\x1f\\x7f]");
	static const QRegularExpression reserved("^(con|prn|aux|nul|com[0-9\\x{b9}\\x{b2}\\x{b3}]|lpt[0-9\\x{b9}\\x{b2}\\x{b3}]|conin\\$|conout\\$)\\s*(\\..*)?$", QRegularExpression::CaseInsensitiveOption);

	if(name.trimmed().isEmpty())					 return QCoreApplication::translate("OriginalFile", "The name is empty.");
	if(forbidden.match(name).hasMatch())			 return QCoreApplication::translate("OriginalFile", "A name cannot contain any of these characters: %1").arg("< > : \" / \\ | ? *");
	if(name.endsWith('.') || name.endsWith(' '))	 return QCoreApplication::translate("OriginalFile", "A name cannot end with a dot or a space.");
	if(reserved.match(name).hasMatch())				 return QCoreApplication::translate("OriginalFile", "Windows does not allow this name.");
	if((name.size() > 255) || (name.toUtf8().size() > 255)) return QCoreApplication::translate("OriginalFile", "The name is too long.");
	return QString();
}

QString OriginalFile::originalProblem(const QString &name)
{
	if(FolderListing::isIgnored(name)) return QCoreApplication::translate("OriginalFile", "Files with such a name are not listed when a medium is read, so this one would seem to be missing.");
	return nameProblem(name);
}

QString OriginalFile::storedName(const QString &name)
{
#ifdef Q_OS_MACOS
	return name.normalized(QString::NormalizationForm_C);		// what Qt makes of the names it reads
#else
	return name;
#endif
}

#if defined(Q_OS_WIN)

static QString systemPath(const QString &path)
{
	const QString native = QDir::toNativeSeparators(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));

	return native.startsWith("\\\\") ? "\\\\?\\UNC\\" + native.mid(2) : "\\\\?\\" + native;
}

bool OriginalFile::rename(const QString &from, const QString &to, QString &error)
{
	// without any flag: neither replaces nor copies
	const QString source = systemPath(from), target = systemPath(to);
	if(MoveFileExW(reinterpret_cast<const wchar_t *>(source.utf16()), reinterpret_cast<const wchar_t *>(target.utf16()), 0)) return true;

	const DWORD code = GetLastError();
	error = ((code == ERROR_ALREADY_EXISTS) || (code == ERROR_FILE_EXISTS)) ? QCoreApplication::translate("OriginalFile", "There is already a file with this name.") : qt_error_string(static_cast<int>(code));
	return false;
}

#else

// Both names lead to the same file, which only has one of them: a file system that does
// not tell capitals from small letters. Two hard links would both be in the list.
static bool isOtherSpelling(const QString &from, const QString &to)
{
	struct stat one, two;
	const QFileInfo target(to);

	if((lstat(QFile::encodeName(from).constData(), &one) != 0) || (lstat(QFile::encodeName(to).constData(), &two) != 0)) return false;
	if((one.st_dev != two.st_dev) || (one.st_ino != two.st_ino)) return false;
	return !QDir(target.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot).contains(target.fileName());
}

bool OriginalFile::rename(const QString &from, const QString &to, QString &error)
{
	const QByteArray source = QFile::encodeName(from), target = QFile::encodeName(to);
	int				 code	= ENOSYS;

#if defined(Q_OS_LINUX) && defined(SYS_renameat2)
	if(syscall(SYS_renameat2, AT_FDCWD, source.constData(), AT_FDCWD, target.constData(), 1u /* RENAME_NOREPLACE */) == 0) return true;
	code = errno;
#elif defined(Q_OS_MACOS)
	if(renamex_np(source.constData(), target.constData(), RENAME_EXCL) == 0) return true;
	code = errno;
#endif

	// Not every file system can do that, e.g. exFAT. Then it is looked up before.
	const bool unable = (code == ENOSYS) || (code == EINVAL) || (code == ENOTSUP) || (code == EOPNOTSUPP);
	if(unable || (code == EEXIST)) {
		struct stat info;
		const bool	exists = (lstat(target.constData(), &info) == 0);
		if(exists && !isOtherSpelling(from, to)) {
			error = QCoreApplication::translate("OriginalFile", "There is already a file with this name.");
			return false;
		}
		if((exists || (errno == ENOENT)) && (::rename(source.constData(), target.constData()) == 0)) return true;
		code = errno;
	}
	error = QString::fromLocal8Bit(strerror(code));
	return false;
}

#endif

// "a.jpg", "a (2).jpg", ...
static QString numbered(const QString &name, int number)
{
	if(number < 2) return name;

	const qsizetype dot	  = name.lastIndexOf('.');
	const QString	add	  = QString(" (%1)").arg(number) + ((dot > 0) ? name.mid(dot) : QString());
	QString			start = (dot > 0) ? name.left(dot) : name;
	// no system takes more than 255
	while(!start.isEmpty() && ((start + add).toUtf8().size() > 255)) start.chop(((start.size() > 1) && start.back().isLowSurrogate()) ? 2 : 1);
	return start + add;
}

QString OriginalFile::copy(const QString &from, const QString &folder, const std::function<bool()> &stop, const std::function<void(qint64)> &copied, QString &error)
{
	const QFileInfo info(from);
	const QString	name = info.fileName();
	const qint64	size = info.size();
	const QDir		target(folder);
	QFile			source(from);
	QFile			helper(target.filePath(".thumbarium-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".part"));

	if(!source.open(QIODevice::ReadOnly)) {
		error = source.errorString();
		return QString();
	}
	if(!helper.open(QIODevice::WriteOnly | QIODevice::NewOnly | QIODevice::Unbuffered)) {
		error = helper.errorString();
		return QString();
	}

	QByteArray buffer(1024 * 1024, Qt::Uninitialized);
	qint64	   done = 0;
	bool	   ok	= true;
	while(ok && !stop()) {
		const qint64 read = source.read(buffer.data(), buffer.size());
		if(read == 0) break;
		ok = (read > 0);
		if(!ok) {
			error = source.errorString();
			break;
		}
		for(qint64 written = 0; ok && (written < read);) {
			const qint64 part = helper.write(buffer.constData() + written, read - written);
			ok		= (part > 0);
			written += qMax<qint64>(part, 0);
		}
		if(!ok) error = helper.errorString();
		done += read;
		if(ok) copied(read);
	}
	const bool stopped = stop();
	if(ok && !stopped && (done != size)) {
		ok	  = false;
		error = QCoreApplication::translate("OriginalFile", "The file could not be read to the end.");
	}
	if(ok && !stopped) helper.setFileTime(info.lastModified(), QFileDevice::FileModificationTime);		// FAT may refuse, the content counts
	helper.close();
	if(ok && !stopped && (helper.error() != QFileDevice::NoError) && (QFileInfo(helper.fileName()).size() != size)) {
		ok	  = false;
		error = helper.errorString();
	}

	if(ok && !stopped) {
		for(int number = 1; number < 10000; number++) {
			const QString free = numbered(name, number);
			if(QFileInfo::exists(target.filePath(free)) || QFileInfo(target.filePath(free)).isSymLink()) continue;
			if(OriginalFile::rename(helper.fileName(), target.filePath(free), error)) return free;
			if(!QFileInfo::exists(target.filePath(free))) break;		// another reason
		}
	}
	helper.remove();
	return QString();
}

#if defined(Q_OS_WIN)

static bool registryNumber(HKEY root, const QString &key, const wchar_t *name, DWORD &value)
{
	DWORD size = sizeof(value);

	return RegGetValueW(root, reinterpret_cast<const wchar_t *>(key.utf16()), name, RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS;
}

// Bytes that still fit into the bin of this volume, 0 if there is none
static qint64 trashRoom(const wchar_t *root)
{
	wchar_t volume[MAX_PATH + 1] = {};
	DWORD	value = 0;

	if(GetDriveTypeW(root) != DRIVE_FIXED) return 0;
	for(HKEY user : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
		if(registryNumber(user, "Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\Explorer", L"NoRecycleFiles", value) && (value != 0)) return 0;
	}
	if(!GetVolumeNameForVolumeMountPointW(root, volume, MAX_PATH)) return 0;

	const QString	name  = QString::fromWCharArray(volume);
	const qsizetype begin = name.indexOf('{'), end = name.indexOf('}');
	if((begin < 0) || (end < begin)) return 0;
	const QString key = "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\BitBucket\\Volume\\" + name.mid(begin, end - begin + 1);
	if(registryNumber(HKEY_CURRENT_USER, key, L"NukeOnDelete", value) && (value != 0)) return 0;

	SHQUERYRBINFO used = {};
	used.cbSize = sizeof(used);
	if(FAILED(SHQueryRecycleBinW(root, &used))) return 0;
	// without a number of its own Windows takes at least a twentieth
	const qint64 capacity = registryNumber(HKEY_CURRENT_USER, key, L"MaxCapacity", value) ? static_cast<qint64>(value) * 1024 * 1024 : QStorageInfo(QString::fromWCharArray(root)).bytesTotal() / 20;
	return qMax<qint64>(0, capacity - used.i64Size);
}

bool OriginalFile::hasTrash(const QString &file, qint64 size, QHash<QString, qint64> &rooms)
{
	// Qt stops if Windows announces to delete for good. This is for the cases in which it
	// does not: a bin that is turned off or too small. For a full one Windows throws away
	// the oldest files without a question, perhaps the first ones of this very job.
	const QString path = QDir::toNativeSeparators(QFileInfo(file).absoluteFilePath());
	wchar_t		  root[MAX_PATH + 1] = {};

	if(!GetVolumePathNameW(reinterpret_cast<const wchar_t *>(path.utf16()), root, MAX_PATH)) return false;
	const QString name = QString::fromWCharArray(root);
	if(!rooms.contains(name)) rooms.insert(name, trashRoom(root));
	qint64 &room = rooms[name];
	if(size >= room) return false;
	room -= size;
	return true;
}

#else

bool OriginalFile::hasTrash(const QString &file, qint64 size, QHash<QString, qint64> &rooms)
{
	Q_UNUSED(file)
	Q_UNUSED(size)
	Q_UNUSED(rooms)
	return true;		// these only move, or fail
}

#endif

bool OriginalFile::moveToTrash(const QString &file)
{
	return QFile::moveToTrash(file);
}

bool OriginalFile::isSameFile(const QString &one, const QString &other)
{
#ifdef Q_OS_WIN
	const std::filesystem::path first(systemPath(one).toStdU16String()), second(systemPath(other).toStdU16String());
#else
	const std::filesystem::path first(one.toStdU16String()), second(other.toStdU16String());
#endif
	std::error_code error;
	const bool		same = std::filesystem::equivalent(first, second, error);

	return same || error;
}
