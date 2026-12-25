// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "entrymodel.h"
#include "previewview.h"

// The stored preview in its own window, arrow keys go through the list
class QTimer;

class PreviewWin : public QDialog
{
	Q_OBJECT

	public:
		PreviewWin(CatalogReader *reader, const EntryModel *model, int row, const PreviewView::ChooseFunction &choose = nullptr, QWidget *parent = nullptr);

		PreviewView *view() const { return mView; }
		void		 load();		// again, its pictures have changed

		DataBase::Id entry() const { return mEntry; }		// 0 if it was removed

	private:
		CatalogReader	 *mReader;
		const EntryModel *mModel;
		PreviewView		 *mView;
		int				  mRow;
		DataBase::Id	  mEntry = 0;

		QTimer			 *mClear;		// the picture before stays for a moment

		QTimer			 *mAgain;		// the catalog cannot be read just now
		size_t			  mStamp = 0;

		void go(int row);
		void step(int step);
		void modelChanged();
};
