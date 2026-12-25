// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "htmlexport.h"

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;

// Asks what becomes web pages, and how
class ExportWin : public QDialog
{
	Q_OBJECT

	public:
		struct Scope {
			QString			   text;		// "Medium \"Holidays\""
			QString			   title;		// proposed for the pages
			DataBase::Id	   below = FolderRecord::TopLevel;
			QSet<DataBase::Id> files;
		};

		ExportWin(const QList<Scope> &scopes, bool encrypted, QWidget *parent = nullptr);

		HtmlExport::Options options() const;
		void accept() override;

	private:
		QList<Scope>	  mScopes;
		QComboBox		 *mScope;
		QLineEdit		 *mTitle;
		QString			  mProposed;
		QLineEdit		 *mFolder;
		QComboBox		 *mView;
		QCheckBox		 *mPages;
		QCheckBox		 *mLarge;
		QCheckBox		 *mPositions;
		QDialogButtonBox *mButtons;
		QLabel			 *mNote;

		void scopeChanged();
		void update();
};
