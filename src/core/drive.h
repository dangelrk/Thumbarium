// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QProcess>
#include <QString>
#include <QStringList>

#include "folderrecord.h"

// What a long reading needs to know of the drive and the computer
namespace Drive
{
	enum Kind {
		Automatic,
		HardDisk,		// one reads, the others work on what it has read
		Solid,			// many readers
		Flash,			// a few readers
		Optical			// one file after the other
	};
	Kind kindFrom(int value);		// Automatic if there is no such kind

	// Never Automatic. "optical", "solid": what the system knows for certain, else the type
	// of the medium in the catalog tells more. "chosen" wins, but a CD stays a CD.
	Kind kindOf(Kind chosen, FolderRecord::Type medium, bool optical, bool solid);

	// Heads have to move there, so that several readers only disturb each other.
	// Also true if the system does not know, as with many USB cases.
	bool isRotating(const QString &path);
	bool isNetwork(const QString &path);
	// Certainly without moving parts: many readers at once are faster there
	bool isSolid(const QString &path);

	// The physical disks behind it. Two media share a drive if they have one in common;
	// all network drives count as one, as a server may have several names.
	QStringList disks(const QString &path);
	// below "block", usually /sys/class/block
	void		addLinuxDisks(const QString &block, const QString &name, QStringList &result, int depth = 0);
	bool		isShared(const QStringList &one, const QStringList &two);
}

// The computer does not fall asleep while this exists. Made and deleted in the
// same thread.
class StayAwake
{
	public:
		StayAwake();
		~StayAwake();

		StayAwake(const StayAwake &) = delete;
		StayAwake &operator=(const StayAwake &) = delete;

	private:
		QProcess mHelper;
};
