// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#ifndef SETTINGSWIN_H
#define SETTINGSWIN_H

#include "database.h"
#include "settingsrecord.h"

#include <QDialog>

namespace Ui {
	class SettingsWin;
}

class SettingsWin : public QDialog
{
		Q_OBJECT

	public:
		explicit SettingsWin(QWidget *parent = 0, SettingsRecord *dbsettings = nullptr);
		~SettingsWin();

	private slots:
		void on_btnSelectDcRaw_clicked();

		void on_btnSelectFfProbe_clicked();

		void on_btnSelectFfMpeg_clicked();

		void on_btnSelectMediaInfo_clicked();

		void on_btnSave_clicked();

		void on_btnCancel_clicked();

		void on_edtFolderIconWidth_valueChanged(int arg1);

		void on_edtFolderIconHeight_valueChanged(int arg1);

		void on_edtThumbnailIconWidth_valueChanged(int arg1);

		void on_edtThumbnailIconHeight_valueChanged(int arg1);

		void on_edtThumbnailStoreWidth_valueChanged(int arg1);

		void on_edtThumbnailStoreHeight_valueChanged(int arg1);

	private:
		SettingsRecord *mDBSettings;
		Ui::SettingsWin	*ui;

		int mLastFolderIconWidth;
		int mLastFolderIconHeight;
		int mLastThumbnailIconWidth;
		int mLastThumbnailIconHeight;
		int mLastThumbnailStoreWidth;
		int mLastThumbnailStoreHeight;

		QString selectExe(const QString &caption);
};

#endif // SETTINGSWIN_H
