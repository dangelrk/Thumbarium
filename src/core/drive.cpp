// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "drive.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStorageInfo>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <winioctl.h>
#endif

bool Drive::isRotating(const QString &path)
{
#if defined(Q_OS_WIN)
	QString volume = QString::fromUtf8(QStorageInfo(path).device());
	if(!volume.startsWith("\\\\?\\Volume{")) return false;		// a network drive: its server copes with several readers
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
#else
	Q_UNUSED(path)
	return false;		// Apple Silicon has no such disks inside, and does not tell about others
#endif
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
