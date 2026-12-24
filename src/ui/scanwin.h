// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "database.h"
#include "folderrecord.h"
#include "scanjob.h"

class QComboBox;
class QLineEdit;
class QPushButton;

// Asks what to read into the catalog
class ScanWin : public QDialog
{
	Q_OBJECT

	public:
		ScanWin(DataBase *db, QWidget *parent = nullptr);

		QString			   path() const;
		QString			   name() const;
		FolderRecord::Type type() const;
		ScanJob::Photos	   photos() const;

		void accept() override;

		static QComboBox *createTypeBox();		// all types of media, with icons

	private slots:
		void choosePath();
		void pathChanged();

	private:
		DataBase	*mDB;
		QLineEdit	*mPath;
		QLineEdit	*mName;
		QComboBox	*mType;
		QComboBox	*mPhotos;
		QPushButton *mStart;
		QString		 mProposedName;
};
