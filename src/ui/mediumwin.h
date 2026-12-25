// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "database.h"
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
		MediumWin(DataBase *db, DataBase::Id medium, QWidget *parent = nullptr);

		void accept() override;

	private:
		DataBase	*mDB;
		FolderRecord mFolder;
		QLineEdit	*mName;
		QComboBox	*mType;
		TypeSelector *mTypes;
};
