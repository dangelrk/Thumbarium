// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "entrymodel.h"
#include "previewview.h"

// The stored preview in its own window, arrow keys go through the list
class PreviewWin : public QDialog
{
	Q_OBJECT

	public:
		PreviewWin(DataBase *db, const EntryModel *model, int row, const PreviewView::ChooseFunction &choose = nullptr, QWidget *parent = nullptr);

		DataBase::Id entry() const { return mEntry; }		// 0 if it was removed

	private:
		DataBase		 *mDB;
		const EntryModel *mModel;
		PreviewView		 *mView;
		int				  mRow;
		DataBase::Id	  mEntry = 0;

		void go(int row);
		void modelChanged();
};
