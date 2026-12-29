// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "drivebox.h"

#include "appsettings.h"

#include <QComboBox>
#include <QCoreApplication>

QComboBox *DriveBox::create()
{
	QComboBox *box = new QComboBox;

	box->setObjectName("drive");
	box->addItem(QCoreApplication::translate("DriveBox", "Automatic"), Drive::Automatic);
	box->addItem(QCoreApplication::translate("DriveBox", "Hard disk"), Drive::HardDisk);
	box->addItem(QCoreApplication::translate("DriveBox", "SSD"), Drive::Solid);
	box->addItem(QCoreApplication::translate("DriveBox", "USB stick, memory card"), Drive::Flash);
	box->addItem(QCoreApplication::translate("DriveBox", "CD, DVD, Blu-ray"), Drive::Optical);
	box->setToolTip(QCoreApplication::translate("DriveBox", "Several files at once are read faster from an SSD, but slower from a hard disk or a CD. What is behind a network drive or an encrypted one cannot be seen from here: unless the type of the medium tells it, \"Automatic\" takes it for a hard disk."));
	return box;
}

Drive::Kind DriveBox::kind(const QComboBox *box)
{
	return Drive::kindFrom(box->currentData().toInt());
}

void DriveBox::setKind(QComboBox *box, Drive::Kind kind)
{
	box->setCurrentIndex(box->findData(kind));
}

static QString keyOf(const QString &token)
{
	return "drives/" + token;
}

Drive::Kind DriveBox::remembered(const QString &token)
{
	return token.isEmpty() ? Drive::Automatic : Drive::kindFrom(AppSettings().value(keyOf(token)).toInt());
}

void DriveBox::remember(const QString &token, Drive::Kind kind)
{
	if(token.isEmpty()) return;

	AppSettings settings;
	if(kind == Drive::Automatic) settings.remove(keyOf(token));
	else						 settings.setValue(keyOf(token), static_cast<int>(kind));
}
