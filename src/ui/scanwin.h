// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "database.h"
#include "folderrecord.h"
#include "scanjob.h"

class QComboBox;
class QLineEdit;
class QLabel;
class QPushButton;
class TypeSelector;

// Asks what to read into the catalog
class ScanWin : public QDialog
{
	Q_OBJECT

	public:
		// "taken": names that are not in the catalog yet, but will be
		ScanWin(DataBase *db, QWidget *parent = nullptr, const QStringList &taken = {});

		QString			   path() const;
		QString			   name() const;
		FolderRecord::Type type() const;
		ScanJob::Photos	   photos() const;
		std::optional<TypeSelection> ownSelection() const;		// none: that of the catalog

		void accept() override;

		static QComboBox *createTypeBox();		// all types of media, with icons

	private slots:
		void choosePath();
		void pathChanged();

	private:
		DataBase	*mDB;
		QStringList	 mTaken;
		bool		 isTaken(const QString &name) const;
		QLineEdit	*mPath;
		QLineEdit	*mName;
		QComboBox	*mType;
		QComboBox	*mPhotos;
		TypeSelector *mTypes;
		QLabel		*mNothing;		// no types are chosen
		QPushButton *mStart;
		QString		 mProposedName;
};
