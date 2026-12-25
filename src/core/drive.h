// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QProcess>
#include <QString>

// What a long reading needs to know of the drive and the computer
namespace Drive
{
	// Heads have to move there, so that several readers only disturb each other.
	// Also true if the system does not know, as with many USB cases.
	bool isRotating(const QString &path);
	bool isNetwork(const QString &path);
	// Certainly without moving parts: many readers at once are faster there
	bool isSolid(const QString &path);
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
