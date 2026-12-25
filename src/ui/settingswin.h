// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "catalogsettings.h"

class QCheckBox;
class QComboBox;
class QFormLayout;
class QLineEdit;
class QPlainTextEdit;
class QTreeWidget;
class TypeSelector;

// Settings of the open catalog
class SettingsWin : public QDialog
{
	Q_OBJECT

	public:
		SettingsWin(DataBase *db, QWidget *parent = nullptr);

		// Files read so far are to be read again, with these settings from before
		bool				   isOutdated() const { return mOutdated; }
		const CatalogSettings &before() const { return mBefore; }

		void accept() override;

	private:
		DataBase		*mDB;
		CatalogSettings	 mBefore;
		CatalogSettings	 mValues;		// as they are changed here
		QString			 mKey;			// group or suffix that is shown
		bool			 mOutdated = false;

		TypeSelector	*mSelector;
		QTreeWidget		*mTypes;
		QFormLayout		*mForm;
		QComboBox		*mThumbSize;
		QComboBox		*mPreviewSize;
		QComboBox		*mFrameSize;
		QComboBox		*mFrames;
		QComboBox		*mQuality;
		QCheckBox		*mOwnFields;
		QPlainTextEdit	*mFields;

		QComboBox		*mMarks;
		QLineEdit		*mMarkName;

		QWidget *createValues();
		QWidget *createMarks();
		void	 showType();
		void	 takeType();		// what was entered for it
		void	 markTypes();
};
