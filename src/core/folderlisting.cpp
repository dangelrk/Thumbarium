// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "folderlisting.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#endif

// what operating systems leave on every volume
static bool isSystemName(const QString &name)
{
	static const QSet<QString> names = {
		"$recycle.bin", "system volume information", "recycler", "lost+found", ".trashes", ".spotlight-v100", ".fseventsd",
		".temporaryitems", ".documentrevisions-v100", ".ds_store", "thumbs.db", "desktop.ini"
	};

	return name.startsWith("._") || name.startsWith(".thumbarium-") || name.startsWith(".Trash-") || names.contains(name.toLower());
}

bool FolderListing::isReachable(const QString &path)
{
#ifdef Q_OS_WIN
	const QStringList parts = path.split('/');
	for(const QString &part : parts) {
		qsizetype end = part.size();
		while((end > 0) && (part.at(end - 1) == ' ')) end--;
		if((end > 0) && (part.at(end - 1) == '.') && (part != ".") && (part != "..")) return false;
	}
#else
	Q_UNUSED(path)
#endif
	return true;
}

bool FolderListing::isSame(qint64 size, qint64 modified, const File &file)
{
	const qint64 shift = qAbs(modified - file.modified), rest = shift % 3600;

	return (size == file.size) && (shift <= 14 * 3600 + 2) && ((rest <= 2) || (rest >= 3598));
}

#ifdef Q_OS_WIN

FolderListing FolderListing::read(const QString &path, const std::function<bool()> &stop)
{
	FolderListing	 result;
	const QDir		 folder(path);
	QString			 pattern = QDir::toNativeSeparators(folder.absoluteFilePath("*"));
	WIN32_FIND_DATAW data;

	// longer paths than 260 characters need this prefix
	if(pattern.startsWith("\\\\")) pattern = "\\\\?\\UNC\\" + pattern.mid(2);
	else						   pattern.prepend("\\\\?\\");

	const HANDLE handle = FindFirstFileExW(reinterpret_cast<const wchar_t *>(pattern.utf16()), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
	if(handle == INVALID_HANDLE_VALUE) {
		// the root of an empty volume has not even "."
		result.complete = (GetLastError() == ERROR_FILE_NOT_FOUND);
		return result;
	}

	do {
		if(stop()) {
			FindClose(handle);
			return result;
		}

		const QString name = QString::fromWCharArray(data.cFileName);
		if((name == ".") || (name == "..") || isSystemName(name)) continue;

		// OneDrive and others mark their files like links, but these are none
		const bool reparse = data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT;
		const bool link	   = reparse && ((data.dwReserved0 == IO_REPARSE_TAG_SYMLINK) || (data.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT));
		if(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			if(!link) result.folders << name;
			continue;
		}

		File file{name, static_cast<qint64>((static_cast<quint64>(data.nFileSizeHigh) << 32) | data.nFileSizeLow), 0};
		const quint64 time = (static_cast<quint64>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
		if(time != 0) file.modified = static_cast<qint64>(time / 10000000) - 11644473600LL;		// from 1601
		if(link) {
			const QFileInfo target(folder.absoluteFilePath(name));
			if(!target.isFile()) continue;
			file.size	  = target.size();
			file.modified = target.lastModified().toSecsSinceEpoch();
		}
		result.files << file;
	} while(FindNextFileW(handle, &data));

	result.complete = (GetLastError() == ERROR_NO_MORE_FILES);
	FindClose(handle);

	return result;
}

#else

FolderListing FolderListing::read(const QString &path, const std::function<bool()> &stop)
{
	FolderListing result;
	DIR			 *folder = opendir(QFile::encodeName(path).constData());

	if(folder == nullptr) return result;

	int errors = 0;		// a damaged entry does not hide the others, but the list is not complete
	while(!stop()) {
		errno = 0;
		const dirent *entry = readdir(folder);
		if(entry == nullptr) {
			result.complete = (errno == 0) && (errors == 0);
			break;
		}

		const QString name = QFile::decodeName(entry->d_name);
		if((name == ".") || (name == "..") || isSystemName(name)) continue;

		struct stat info;
		if(fstatat(dirfd(folder), entry->d_name, &info, AT_SYMLINK_NOFOLLOW) != 0) {
			if(errno == ENOENT) continue;		// deleted at this moment
			if(++errors > 10) break;
			continue;
		}
		if(S_ISDIR(info.st_mode)) {
			result.folders << name;
			continue;
		}
		if(S_ISLNK(info.st_mode) && (fstatat(dirfd(folder), entry->d_name, &info, 0) != 0)) continue;	// leads nowhere
		if(S_ISREG(info.st_mode)) result.files << File{name, static_cast<qint64>(info.st_size), static_cast<qint64>(info.st_mtime)};
	}
	closedir(folder);

	return result;
}

#endif
