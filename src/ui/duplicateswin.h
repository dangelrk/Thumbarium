// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "duplicatechoice.h"

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QTreeWidget;
class QTreeWidgetItem;

// Which folders are searched for duplicate films
class DuplicatesWin : public QDialog
{
	Q_OBJECT

	public:
		typedef QHash<DataBase::Id, int> Films;		// in each folder alone

		DuplicatesWin(const FolderTreePointer &tree, const DuplicateChoice &choice, QWidget *parent = nullptr);

		void			setFilms(const Films &films);		// may come later
		DuplicateChoice choice() const { return mChoice; }

	private:
		FolderTreePointer mTree;
		DuplicateChoice	  mChoice;
		Films			  mFilms;
		bool			  mCounted = false;

		QTreeWidget	   *mFolders;
		QPlainTextEdit *mExceptions;
		QCheckBox	   *mSimilar;
		QCheckBox	   *mApart;
		QList<Qt::CheckState> mStates;		// of all folders, as they are shown
		QLabel		   *mCount;

		void addChildren(QTreeWidgetItem *item, int node);
		void refresh();
};
