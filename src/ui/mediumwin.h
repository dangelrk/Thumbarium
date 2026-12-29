// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>
#include <QStringList>

#include "database.h"
#include "drive.h"
#include "folderrecord.h"

class QComboBox;
class QLineEdit;
class QPushButton;
class TypeSelector;

// Changes name, type and chosen files of a medium in the catalog
class MediumWin : public QDialog
{
	Q_OBJECT

	public:
		// "taken": names of media that are still to be read
		// "reading": its files are being read just now, by the types chosen before
		MediumWin(DataBase *db, DataBase::Id medium, QWidget *parent = nullptr, const QStringList &taken = {}, bool reading = false);

		QString		name() const;
		Drive::Kind drive() const;

		void accept() override;

	private:
		DataBase	*mDB;
		FolderRecord mFolder;
		QString		 mToken;		// numbers are given again
		QStringList	 mTaken;
		QLineEdit	*mName;
		QComboBox	*mType;
		QComboBox	*mDrive;
		TypeSelector *mTypes;

		QString token() const;
};
