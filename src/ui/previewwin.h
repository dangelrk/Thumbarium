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
		PreviewWin(DataBase *db, const EntryModel *model, int row, QWidget *parent = nullptr);

		int row() const { return mRow; }

	private:
		DataBase		 *mDB;
		const EntryModel *mModel;
		PreviewView		 *mView;
		int				  mRow;

		void go(int row);
};
