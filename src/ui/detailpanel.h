// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QWidget>

#include "entrymodel.h"
#include "previewview.h"

class QLabel;
class QPushButton;

// Preview and data of the selected file
class DetailPanel : public QWidget
{
	Q_OBJECT

	public:
		explicit DetailPanel(QWidget *parent = nullptr);

		void showEntry(DataBase *db, const EntryModel::Item &item);
		void clear();

		PreviewView *preview() const { return mView; }

	signals:
		void previewRequested();
		void openRequested();

	private:
		PreviewView *mView;
		QLabel		*mName;
		QLabel		*mData;
		QString		 mRows;
		QPushButton *mOpen;

		void addRow(const QString &label, const QString &text);
};
