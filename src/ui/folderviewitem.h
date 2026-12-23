// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QWidget>
#include <QIcon>

#include "folderrecord.h"

#include "ui_folderwidget.h"

class FolderViewItem : public QWidget
{
	Q_OBJECT

	public:
		enum Type {
			FT_Generic
		};

		explicit FolderViewItem(QWidget *widget, FolderRecord *folder, QObject *folderview, int width, int height);
		virtual ~FolderViewItem();

	private:
		FolderRecord	 *mFolder;
		DataBase::Id	  mId;
		QIcon			  mIcon;

		Ui::folderWidget  ui;

	private slots:
		void folder_clicked();

	signals:
		void selectFolder(DataBase::Id folderid);

};
