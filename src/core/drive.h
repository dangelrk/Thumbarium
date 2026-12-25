// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QProcess>
#include <QString>
#include <QStringList>

// What a long reading needs to know of the drive and the computer
namespace Drive
{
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
