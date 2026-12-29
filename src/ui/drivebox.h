// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QString>

#include "drive.h"

class QComboBox;

// What kind of drive a medium is read from, as chosen by the user. The catalog does not
// know it: the same medium may be on a server today and in this computer tomorrow.
namespace DriveBox
{
	QComboBox  *create();
	Drive::Kind kind(const QComboBox *box);
	void		setKind(QComboBox *box, Drive::Kind kind);

	// in the program settings, for the next time the medium with this token is read
	Drive::Kind remembered(const QString &token);
	void		remember(const QString &token, Drive::Kind kind);
}
