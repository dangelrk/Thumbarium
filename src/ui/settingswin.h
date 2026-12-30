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

		// What the user wants for the files that are in the catalog already: those that get
		// larger pictures are read again, smaller ones are made from what is there
		enum Shrink {
			Nothing,
			Changed,		// where the settings are other ones now
			All				// whatever is larger than they say
		};
		bool				   isOutdated() const { return mOutdated; }
		Shrink				   shrink() const { return mShrink; }
		const CatalogSettings &before() const { return mBefore; }

		void accept() override;

	private:
		DataBase		*mDB;
		CatalogSettings	 mBefore;
		CatalogSettings	 mValues;		// as they are changed here
		QString			 mKey;			// group or suffix that is shown
		bool			 mOutdated = false;
		Shrink			 mShrink   = Nothing;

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
		void	 shrinkAll();
		QWidget *createMarks();
		void	 showType();
		void	 takeType();		// what was entered for it
		void	 markTypes();
};
