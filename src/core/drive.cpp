// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "drive.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStorageInfo>

#include <algorithm>

#ifdef Q_OS_MACOS
#include <IOKit/IOBSD.h>
#include <IOKit/IOKitLib.h>
#endif
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <winioctl.h>
#endif

#if defined(Q_OS_MACOS)
// "Solid State" or "Rotational", empty if the drive does not tell, as with some USB
// cases. The disk itself is somewhere above the volume.
static QString mediumType(const QString &path)
{
	const QByteArray device = QStorageInfo(path).device();
	QString			 result;

	if(!device.startsWith("/dev/")) return result;
	const io_service_t service = IOServiceGetMatchingService(MACH_PORT_NULL, IOBSDNameMatching(MACH_PORT_NULL, 0, device.mid(5).constData()));
	if(service == IO_OBJECT_NULL) return result;
	const CFTypeRef found = IORegistryEntrySearchCFProperty(service, kIOServicePlane, CFSTR("Device Characteristics"), kCFAllocatorDefault, kIORegistryIterateRecursively | kIORegistryIterateParents);
	IOObjectRelease(service);
	if(found == nullptr) return result;
	if(CFGetTypeID(found) == CFDictionaryGetTypeID()) {
		const CFTypeRef type = CFDictionaryGetValue(static_cast<CFDictionaryRef>(found), CFSTR("Medium Type"));
		if((type != nullptr) && (CFGetTypeID(type) == CFStringGetTypeID())) result = QString::fromCFString(static_cast<CFStringRef>(type));
	}
	CFRelease(found);
	return result;
}
#endif

Drive::Kind Drive::kindFrom(int value)
{
	return ((value > Automatic) && (value <= Optical)) ? static_cast<Kind>(value) : Automatic;
}

Drive::Kind Drive::kindOf(Kind chosen, FolderRecord::Type medium, bool optical, bool solid)
{
	if(optical)				return Optical;
	if(chosen != Automatic) return chosen;
	if(solid)				return Solid;

	switch(medium) {
		case FolderRecord::FR_CD:
		case FolderRecord::FR_DVD:
		case FolderRecord::FR_BD:	 return Optical;
		case FolderRecord::FR_FLASH: return Flash;
		// Also behind a network drive there is a disk, and nobody knows of which kind: with
		// an SSD little is lost, with a hard disk several readers only disturb each other
		default:					 return HardDisk;
	}
}

bool Drive::isRotating(const QString &path)
{
#if defined(Q_OS_WIN)
	QString volume = QString::fromUtf8(QStorageInfo(path).device());
	if(!volume.startsWith("\\\\?\\Volume{")) return false;		// a network drive, see kindOf()
	if(volume.endsWith('\\')) volume.chop(1);

	// without access rights, so that nobody has to be administrator
	const HANDLE handle = CreateFileW(reinterpret_cast<const wchar_t *>(volume.utf16()), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
	if(handle == INVALID_HANDLE_VALUE) return true;

	STORAGE_PROPERTY_QUERY		   query  = {};
	DEVICE_SEEK_PENALTY_DESCRIPTOR answer = {};
	DWORD						   size	  = 0;
	query.PropertyId = StorageDeviceSeekPenaltyProperty;
	query.QueryType	 = PropertyStandardQuery;
	const bool known = DeviceIoControl(handle, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query), &answer, sizeof(answer), &size, nullptr) && (size >= sizeof(answer));
	CloseHandle(handle);

	return !known || answer.IncursSeekPenalty;
#elif defined(Q_OS_LINUX)
	// a partition is a folder below its disk
	const QString device = QFileInfo(QString::fromLocal8Bit(QStorageInfo(path).device())).canonicalFilePath();
	if(device.isEmpty()) return false;		// a network drive, or in memory
	const QString block = QFileInfo("/sys/class/block/" + QFileInfo(device).fileName()).canonicalFilePath();
	for(const QString &folder : {block, QFileInfo(block).path()}) {
		QFile file(folder + "/queue/rotational");
		if(file.open(QIODevice::ReadOnly)) return file.readAll().trimmed() != "0";
	}
	return true;
#elif defined(Q_OS_MACOS)
	return QStorageInfo(path).device().startsWith("/dev/") && (mediumType(path) != "Solid State");
#else
	Q_UNUSED(path)
	return false;
#endif
}

// nobody knows, so it could be any
static const char *UnknownDisk = "?";

bool Drive::isShared(const QStringList &one, const QStringList &two)
{
	if(one.isEmpty() || two.isEmpty() || one.contains(UnknownDisk) || two.contains(UnknownDisk)) return true;
	return std::any_of(one.cbegin(), one.cend(), [&two](const QString &disk) { return two.contains(disk); });
}

// A partition is part of its disk, or of a RAID; LVM, LUKS and RAID are made of others
void Drive::addLinuxDisks(const QString &block, const QString &name, QStringList &result, int depth)
{
	const QString device = QFileInfo(block + '/' + name).canonicalFilePath();
	if(device.isEmpty() || (depth > 8)) return;

	if(QFile::exists(device + "/partition")) {
		addLinuxDisks(block, QFileInfo(QFileInfo(device).path()).fileName(), result, depth + 1);
		return;
	}
	const QStringList below = QDir(device + "/slaves").entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot);
	for(const QString &part : below) addLinuxDisks(block, part, result, depth + 1);
	if(below.isEmpty() && !result.contains(name)) result << name;
}

QStringList Drive::disks(const QString &path)
{
	QStringList result;

	if(isNetwork(path)) return {"network"};
#if defined(Q_OS_MACOS)
	// APFS has disks of its own, the real ones are above them
	const QByteArray device = QStorageInfo(path).device();
	if(!device.startsWith("/dev/")) return {UnknownDisk};
	const io_service_t service = IOServiceGetMatchingService(MACH_PORT_NULL, IOBSDNameMatching(MACH_PORT_NULL, 0, device.mid(5).constData()));
	if(service == IO_OBJECT_NULL) return {UnknownDisk};
	io_iterator_t above = IO_OBJECT_NULL;
	if(IORegistryEntryCreateIterator(service, kIOServicePlane, kIORegistryIterateRecursively | kIORegistryIterateParents, &above) == KERN_SUCCESS) {
		for(io_registry_entry_t entry; (entry = IOIteratorNext(above)) != IO_OBJECT_NULL; IOObjectRelease(entry)) {
			uint64_t id = 0;
			if(!IOObjectConformsTo(entry, "IOBlockStorageDevice") || (IORegistryEntryGetRegistryEntryID(entry, &id) != KERN_SUCCESS)) continue;
			if(const QString disk = QString::number(id); !result.contains(disk)) result << disk;
		}
		IOObjectRelease(above);
	}
	IOObjectRelease(service);
#elif defined(Q_OS_WIN)
	QString volume = QString::fromUtf8(QStorageInfo(path).device());
	if(volume.endsWith('\\')) volume.chop(1);
	const HANDLE handle = CreateFileW(reinterpret_cast<const wchar_t *>(volume.utf16()), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
	if(handle == INVALID_HANDLE_VALUE) return {UnknownDisk};

	DWORD				  size	 = 0;
	STORAGE_DEVICE_NUMBER number = {};
	alignas(VOLUME_DISK_EXTENTS) char buffer[sizeof(VOLUME_DISK_EXTENTS) + 31 * sizeof(DISK_EXTENT)] = {};
	const VOLUME_DISK_EXTENTS *parts = reinterpret_cast<const VOLUME_DISK_EXTENTS *>(buffer);
	if(DeviceIoControl(handle, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, nullptr, 0, buffer, sizeof(buffer), &size, nullptr)) {
		for(DWORD i = 0; i < parts->NumberOfDiskExtents; i++) {
			if(const QString disk = QString::number(parts->Extents[i].DiskNumber); !result.contains(disk)) result << disk;
		}
	} else if(DeviceIoControl(handle, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &number, sizeof(number), &size, nullptr)) {
		result << QString("%1-%2").arg(number.DeviceType).arg(number.DeviceNumber);		// a CD has no extents, and is counted for itself
	}
	CloseHandle(handle);
#elif defined(Q_OS_LINUX)
	const QString device = QFileInfo(QString::fromLocal8Bit(QStorageInfo(path).device())).canonicalFilePath();
	if(!device.isEmpty()) addLinuxDisks("/sys/class/block", QFileInfo(device).fileName(), result);
#endif
	return result.isEmpty() ? QStringList{UnknownDisk} : result;
}

bool Drive::isNetwork(const QString &path)
{
	const QStorageInfo volume(path);
#ifdef Q_OS_WIN
	return !volume.device().startsWith("\\\\?\\Volume{");
#else
	static const QByteArrayList types = {"nfs", "nfs4", "cifs", "smb3", "smbfs", "afpfs", "webdav", "fuse.sshfs"};
	return types.contains(volume.fileSystemType());
#endif
}

bool Drive::isSolid(const QString &path)
{
	if(isNetwork(path)) return false;
#if defined(Q_OS_MACOS)
	return mediumType(path) == "Solid State";
#elif defined(Q_OS_LINUX)
	return QStorageInfo(path).device().startsWith("/dev/") && !isRotating(path);
#else
	return !isRotating(path);
#endif
}

StayAwake::StayAwake()
{
#if defined(Q_OS_WIN)
	SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);
#else
	// both end by themselves when this program is gone
	const QString id = QString::number(QCoreApplication::applicationPid());
#if defined(Q_OS_MACOS)
	mHelper.start("/usr/bin/caffeinate", {"-i", "-w", id});
#else
	mHelper.start("systemd-inhibit", {"--what=idle:sleep", "--who=Thumbarium", "--why=Reading a medium", "--mode=block", "tail", "--pid=" + id, "-f", "/dev/null"});
#endif
	mHelper.waitForStarted(2000);		// if there is none, it goes on without
#endif
}

StayAwake::~StayAwake()
{
#ifdef Q_OS_WIN
	SetThreadExecutionState(ES_CONTINUOUS);
#else
	if(mHelper.state() != QProcess::NotRunning) {
		mHelper.terminate();
		if(!mHelper.waitForFinished(2000)) mHelper.kill();
		mHelper.waitForFinished(1000);
	}
#endif
}
